// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Assets.h"
#include "Renderer/ShaderCache.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cassert>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using Microsoft::WRL::ComPtr;
using namespace Sandbox3D;
using namespace Sandbox3D::Engine;

int main()
{
    ComPtr<IDXGIFactory4> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
    {
        std::cerr << "[Test] Failed to create DXGI factory.\n";
        return 1;
    }

    ComPtr<ID3D12Device> device;
    if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
    {
        ComPtr<IDXGIAdapter> warpAdapter;
        if (FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warpAdapter))) ||
            FAILED(D3D12CreateDevice(warpAdapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
        {
            std::cerr << "[Test] Failed to create D3D12 device.\n";
            return 1;
        }
    }

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))))
    {
        std::cerr << "[Test] Failed to create D3D12 command queue.\n";
        return 1;
    }

    const std::filesystem::path tempWorkspace = "intermediate/tests_watcher_workspace";
    std::error_code ec;
    std::filesystem::remove_all(tempWorkspace, ec);
    std::filesystem::create_directories(tempWorkspace / "resources" / "shared" / "materials", ec);
    std::filesystem::create_directories(tempWorkspace / "source" / "Shaders", ec);
    Renderer::ShaderCache::Get().SetCacheDirectory(tempWorkspace / "cache" / "shaders");

    // Seed initial loose .mat and .hlsli + .hlsl files in the isolated test workspace
    const std::filesystem::path matFile = tempWorkspace / "resources" / "shared" / "materials" / "live_test.mat";
    {
        std::ofstream out(matFile, std::ios::trunc);
        out << "name = LiveTest\nshader = StandardPBR\nroughness = 0.25\nmetallic = 0.0\n";
    }

    const std::filesystem::path headerFile = tempWorkspace / "source" / "Shaders" / "LiveCommon.hlsli";
    {
        std::ofstream out(headerFile, std::ios::trunc);
        out << "static const float kTintScale = 1.0f;\n";
    }

    const std::filesystem::path hlslFile = tempWorkspace / "source" / "Shaders" / "LiveShader.hlsl";
    {
        std::ofstream out(hlslFile, std::ios::trunc);
        out << "#include \"LiveCommon.hlsli\"\n"
               "float4 PSMain() : SV_TARGET { return float4(kTintScale, 0.0f, 0.0f, 1.0f); }\n";
    }

    Assets::Initialise(device.Get(), queue.Get(), AssetOperatingMode::Editor, tempWorkspace);

    const auto matHandle = Assets::Load<Renderer::Material>("shared/materials/live_test.mat");
    assert(matHandle.IsValid());
    assert(std::abs(Assets::TryGet(matHandle)->GetRoughness() - 0.25f) < 1e-5f);

    const auto psHandle = Assets::LoadShader("shaders/LiveShader.hlsl", "PSMain", Renderer::ShaderStage::Pixel);
    assert(psHandle.IsValid());
    const uint64_t initialShaderGen = Assets::GetShaderGeneration();

    // Modify the .mat file and the included .hlsli header on disc, plus add a brand-new .mat file
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    {
        std::ofstream out(matFile, std::ios::trunc);
        out << "name = LiveTest\nshader = StandardPBR\nroughness = 0.85\nmetallic = 1.0\n";
    }
    {
        std::ofstream out(headerFile, std::ios::trunc);
        out << "static const float kTintScale = 0.42f;\n";
    }
    const std::filesystem::path addedMatFile = tempWorkspace / "resources" / "shared" / "materials" / "added.mat";
    {
        std::ofstream out(addedMatFile, std::ios::trunc);
        out << "name = AddedMat\nshader = Unlit\nroughness = 0.5\n";
    }

    // Wait past the write-settle window and poll hot-reloads
    size_t totalReloaded = 0;
    for (int attempt = 0; attempt < 20 && (totalReloaded < 2 || Assets::FindDirectoryEntry("shared/materials/added.mat") == nullptr); ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        totalReloaded += Assets::PollHotReloads();
    }

    // Verify in-place Material hot-reload preserved handle while updating PBR values
    assert(Assets::TryGet(matHandle) != nullptr);
    assert(std::abs(Assets::TryGet(matHandle)->GetRoughness() - 0.85f) < 1e-5f);
    assert(std::abs(Assets::TryGet(matHandle)->GetMetallic() - 1.0f) < 1e-5f);

    // Verify newly added file was automatically indexed
    assert(Assets::FindDirectoryEntry("shared/materials/added.mat") != nullptr);

    // Verify modifying an #include (.hlsli) invalidated ShaderCache, recompiled LiveShader.hlsl, and bumped shader generation
    assert(Assets::GetShaderGeneration() > initialShaderGen);
    assert(Assets::TryGet(psHandle) != nullptr && Assets::TryGet(psHandle)->GetBufferSize() > 0);

    Assets::Shutdown();
    std::filesystem::remove_all(tempWorkspace, ec);

    std::cout << "[Test] All AssetWatcher live hot-reload and #include shader invalidation tests passed.\n";
    return 0;
}
