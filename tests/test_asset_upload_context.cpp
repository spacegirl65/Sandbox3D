// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/AssetUploadContext.h"
#include "Renderer/Texture.h"

#include <cassert>
#include <dxgi1_6.h>
#include <iostream>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using namespace Sandbox3D;
using Microsoft::WRL::ComPtr;

int main()
{
    std::cout << "=== Running D3D12 AssetUploadContext Verification ===\n\n";

    // Headless safe operation check
    {
        Engine::AssetUploadContext nullCtx;
        assert(!nullCtx.IsInitialised());
        assert(nullCtx.AcquireCommandList() == nullptr);
        assert(nullCtx.CollectGarbage() == 0);
        nullCtx.WaitForIdle();
    }

    ComPtr<IDXGIFactory4> factory;
    HR_CHECK(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));

    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i)
    {
        DXGI_ADAPTER_DESC1 desc{};
        adapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
        {
            continue;
        }
        break;
    }

    if (!adapter)
    {
        std::cout << "  Notice: Hardware GPU unavailable, skipping D3D12 upload batch test.\n";
        return 0;
    }

    ComPtr<ID3D12Device> device;
    HR_CHECK(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    HR_CHECK(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)));

    Engine::AssetUploadContext uploadCtx;
    uploadCtx.Initialise(device.Get(), queue.Get());
    assert(uploadCtx.IsInitialised());

    std::cout << "[Test] Verifying batched GPU texture uploads and staging buffer retirement...\n";
    uploadCtx.BeginBatch();
    assert(uploadCtx.IsInBatch());

    ComPtr<ID3D12Resource> stagingA;
    auto texA = Renderer::Texture::LoadFromDds(
        device.Get(),
        uploadCtx.AcquireCommandList(),
        "resources/environment/terrain/textures/uncut_grass_1_normal.dds",
        stagingA,
        "BatchTexA"
    );
    uploadCtx.TrackStagingResource(stagingA);

    ComPtr<ID3D12Resource> stagingB;
    auto texB = Renderer::Texture::LoadFromDds(
        device.Get(),
        uploadCtx.AcquireCommandList(),
        "resources/environment/terrain/textures/uncut_grass_1_orm.dds",
        stagingB,
        "BatchTexB"
    );
    uploadCtx.TrackStagingResource(stagingB);

    uploadCtx.EndBatch(false);
    assert(!uploadCtx.IsInBatch());
    assert(texA != nullptr && texB != nullptr);

    uploadCtx.WaitForIdle();
    assert(uploadCtx.PendingRetirementCount() == 0);
    std::cout << "  Passed: Batched texture uploads submitted and staging resources retired cleanly.\n";

    std::cout << "[Test] Verifying fence-gated RetireResource for hot-reloaded GPU textures...\n";
    const uint64_t retireFence = uploadCtx.RetireResource(texA->GetResource());
    assert(retireFence > 0ull);
    texA.reset();

    uploadCtx.WaitForIdle();
    assert(uploadCtx.PendingRetirementCount() == 0);
    uploadCtx.Shutdown();
    assert(!uploadCtx.IsInitialised());
    std::cout << "  Passed: Fence-gated RetireResource and Shutdown verified.\n";

    std::cout << "\n>>> All AssetUploadContext Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
