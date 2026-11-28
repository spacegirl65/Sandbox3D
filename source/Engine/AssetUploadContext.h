// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Renderer/DxCheck.h"

#include <d3d12.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Sandbox3D::Engine
{
    using Microsoft::WRL::ComPtr;

    // Manages batched D3D12 asset upload command lists, staging buffers, and fence-gated GPU resource retirement
    class AssetUploadContext final
    {
    public:
        AssetUploadContext() noexcept = default;
        ~AssetUploadContext() noexcept;

        AssetUploadContext(const AssetUploadContext&) = delete;
        AssetUploadContext& operator=(const AssetUploadContext&) = delete;
        AssetUploadContext(AssetUploadContext&&) noexcept = delete;
        AssetUploadContext& operator=(AssetUploadContext&&) noexcept = delete;

        void Initialise(ID3D12Device* device, ID3D12CommandQueue* commandQueue);
        void Shutdown() noexcept;

        [[nodiscard]] bool IsInitialised() const noexcept { return m_device != nullptr && m_commandQueue != nullptr; }
        [[nodiscard]] ID3D12Device* GetDevice() const noexcept { return m_device; }
        [[nodiscard]] ID3D12CommandQueue* GetCommandQueue() const noexcept { return m_commandQueue; }

        // Opens or nests an upload batch so multiple texture/buffer uploads share a single command list submission
        void BeginBatch();
        void EndBatch(bool waitForCompletion = false);
        [[nodiscard]] bool IsInBatch() const noexcept { return m_batchDepth > 0u; }

        // Returns an open, recording upload command list (opening one automatically if needed)
        [[nodiscard]] ID3D12GraphicsCommandList* AcquireCommandList();

        // Retains an upload-heap staging buffer until the currently recording upload batch completes on the GPU
        void TrackStagingResource(ComPtr<ID3D12Resource> stagingResource);

        // Submits any currently open upload commands immediately (unless nested inside an active BeginBatch scope)
        uint64_t FlushUploads(bool waitForCompletion = false);

        // Queues an in-flight GPU resource (e.g. from a hot-reloaded Mesh or Texture) to be freed after the queue passes a newly signalled fence
        uint64_t RetireResource(ComPtr<ID3D12Pageable> resource);

        // Releases all retired GPU resources and upload staging buffers whose fence values have completed
        size_t CollectGarbage() noexcept;

        // Blocks until all submitted uploads and queued retirements have completed on the GPU, then frees them
        void WaitForIdle();

        [[nodiscard]] size_t PendingRetirementCount() const noexcept { return m_retiredResources.size(); }

    private:
        struct RetiredEntry
        {
            uint64_t               fenceValue{ 0ull };
            ComPtr<ID3D12Pageable> resource;
        };

        void EnsureRecording();
        uint64_t SignalFence();
        void WaitForFence(uint64_t fenceValue) noexcept;

        ID3D12Device*                     m_device{ nullptr };
        ID3D12CommandQueue*               m_commandQueue{ nullptr };
        ComPtr<ID3D12CommandAllocator>    m_commandAllocator;
        ComPtr<ID3D12GraphicsCommandList> m_commandList;
        ComPtr<ID3D12Fence>               m_fence;
        HANDLE                            m_fenceEvent{ nullptr };

        uint64_t                          m_nextFenceValue{ 1ull };
        uint64_t                          m_lastUploadFenceValue{ 0ull };
        uint32_t                          m_batchDepth{ 0u };
        bool                              m_isRecording{ false };

        std::vector<ComPtr<ID3D12Resource>> m_activeStagingBuffers;
        std::vector<RetiredEntry>           m_retiredResources;
    };
}
