// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "AssetUploadContext.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace Sandbox3D::Engine
{
    AssetUploadContext::~AssetUploadContext() noexcept
    {
        Shutdown();
    }

    void AssetUploadContext::Initialise(ID3D12Device* device, ID3D12CommandQueue* commandQueue)
    {
        Shutdown();

        if (!device || !commandQueue)
        {
            return;
        }

        m_device       = device;
        m_commandQueue = commandQueue;

        HR_CHECK(m_device->CreateCommandAllocator(
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            IID_PPV_ARGS(&m_commandAllocator)
        ));

        HR_CHECK(m_device->CreateCommandList(
            0,
            D3D12_COMMAND_LIST_TYPE_DIRECT,
            m_commandAllocator.Get(),
            nullptr,
            IID_PPV_ARGS(&m_commandList)
        ));

        // Close immediately so EnsureRecording can uniformly reset the allocator and command list
        HR_CHECK(m_commandList->Close());
        m_isRecording = false;

        HR_CHECK(m_device->CreateFence(0ull, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)));
        m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!m_fenceEvent)
        {
            HR_CHECK(HRESULT_FROM_WIN32(GetLastError()));
        }

        m_nextFenceValue       = 1ull;
        m_lastUploadFenceValue = 0ull;
        m_batchDepth           = 0u;
    }

    void AssetUploadContext::Shutdown() noexcept
    {
        if (IsInitialised())
        {
            try
            {
                if (m_isRecording)
                {
                    m_batchDepth = 0u;
                    (void)FlushUploads(true);
                }
                WaitForIdle();
            }
            catch (...)
            {
            }
        }

        m_activeStagingBuffers.clear();
        m_retiredResources.clear();
        m_commandList.Reset();
        m_commandAllocator.Reset();
        m_fence.Reset();

        if (m_fenceEvent)
        {
            CloseHandle(m_fenceEvent);
            m_fenceEvent = nullptr;
        }

        m_device               = nullptr;
        m_commandQueue         = nullptr;
        m_nextFenceValue       = 1ull;
        m_lastUploadFenceValue = 0ull;
        m_batchDepth           = 0u;
        m_isRecording          = false;
    }

    void AssetUploadContext::BeginBatch()
    {
        if (!IsInitialised())
        {
            return;
        }

        ++m_batchDepth;
        EnsureRecording();
    }

    void AssetUploadContext::EndBatch(bool waitForCompletion)
    {
        if (!IsInitialised() || m_batchDepth == 0u)
        {
            return;
        }

        --m_batchDepth;
        if (m_batchDepth == 0u)
        {
            (void)FlushUploads(waitForCompletion);
        }
    }

    ID3D12GraphicsCommandList* AssetUploadContext::AcquireCommandList()
    {
        if (!IsInitialised())
        {
            return nullptr;
        }

        EnsureRecording();
        return m_commandList.Get();
    }

    void AssetUploadContext::TrackStagingResource(ComPtr<ID3D12Resource> stagingResource)
    {
        if (stagingResource)
        {
            m_activeStagingBuffers.push_back(std::move(stagingResource));
        }
    }

    uint64_t AssetUploadContext::FlushUploads(bool waitForCompletion)
    {
        if (!IsInitialised())
        {
            return 0ull;
        }

        if (m_batchDepth > 0u && !waitForCompletion)
        {
            return m_lastUploadFenceValue;
        }

        if (!m_isRecording)
        {
            if (waitForCompletion && m_lastUploadFenceValue > 0ull)
            {
                WaitForFence(m_lastUploadFenceValue);
                (void)CollectGarbage();
            }
            return m_lastUploadFenceValue;
        }

        HR_CHECK(m_commandList->Close());
        m_isRecording = false;

        ID3D12CommandList* commandLists[] = { m_commandList.Get() };
        m_commandQueue->ExecuteCommandLists(1u, commandLists);

        const uint64_t fenceValue = SignalFence();
        m_lastUploadFenceValue    = fenceValue;

        for (auto& staging : m_activeStagingBuffers)
        {
            if (staging)
            {
                m_retiredResources.push_back(RetiredEntry{
                    .fenceValue = fenceValue,
                    .resource   = std::move(staging)
                });
            }
        }
        m_activeStagingBuffers.clear();

        if (waitForCompletion)
        {
            WaitForFence(fenceValue);
            (void)CollectGarbage();
        }
        else
        {
            (void)CollectGarbage();
        }

        return fenceValue;
    }

    uint64_t AssetUploadContext::RetireResource(ComPtr<ID3D12Pageable> resource)
    {
        if (!resource)
        {
            return 0ull;
        }

        if (!IsInitialised())
        {
            resource.Reset();
            return 0ull;
        }

        const uint64_t fenceValue = SignalFence();
        m_retiredResources.push_back(RetiredEntry{
            .fenceValue = fenceValue,
            .resource   = std::move(resource)
        });
        (void)CollectGarbage();
        return fenceValue;
    }

    size_t AssetUploadContext::CollectGarbage() noexcept
    {
        if (!m_fence || m_retiredResources.empty())
        {
            return 0;
        }

        const uint64_t completedFence = m_fence->GetCompletedValue();
        const size_t beforeCount      = m_retiredResources.size();

        std::erase_if(m_retiredResources, [completedFence](const RetiredEntry& entry) noexcept
        {
            return entry.fenceValue <= completedFence;
        });

        return beforeCount - m_retiredResources.size();
    }

    void AssetUploadContext::WaitForIdle()
    {
        if (!IsInitialised())
        {
            m_activeStagingBuffers.clear();
            m_retiredResources.clear();
            return;
        }

        if (m_isRecording)
        {
            m_batchDepth = 0u;
            (void)FlushUploads(true);
        }

        const uint64_t drainFence = SignalFence();
        WaitForFence(drainFence);
        (void)CollectGarbage();
    }

    void AssetUploadContext::EnsureRecording()
    {
        if (m_isRecording)
        {
            return;
        }

        // Guarantee previous GPU execution on this allocator has completed before resetting it
        if (m_lastUploadFenceValue > 0ull)
        {
            WaitForFence(m_lastUploadFenceValue);
        }
        (void)CollectGarbage();

        HR_CHECK(m_commandAllocator->Reset());
        HR_CHECK(m_commandList->Reset(m_commandAllocator.Get(), nullptr));
        m_isRecording = true;
    }

    uint64_t AssetUploadContext::SignalFence()
    {
        const uint64_t fenceValue = m_nextFenceValue++;
        HR_CHECK(m_commandQueue->Signal(m_fence.Get(), fenceValue));
        return fenceValue;
    }

    void AssetUploadContext::WaitForFence(uint64_t fenceValue) noexcept
    {
        if (!m_fence || fenceValue == 0ull)
        {
            return;
        }

        if (m_fence->GetCompletedValue() < fenceValue && m_fenceEvent)
        {
            if (SUCCEEDED(m_fence->SetEventOnCompletion(fenceValue, m_fenceEvent)))
            {
                WaitForSingleObject(m_fenceEvent, INFINITE);
            }
        }
    }
}
