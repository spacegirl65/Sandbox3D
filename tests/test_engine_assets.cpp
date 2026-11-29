// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Assets.h"

#include <cassert>
#include <dxgi1_6.h>
#include <filesystem>
#include <iostream>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

using namespace Sandbox3D;
using namespace Sandbox3D::Engine;
using Microsoft::WRL::ComPtr;

int main()
{
    std::cout << "=== Running Engine::Assets Dual-Mode Facade Verification ===\n\n";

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

    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    if (adapter)
    {
        HR_CHECK(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        HR_CHECK(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)));
    }

    std::cout << "[Test] Initialising Engine::Assets in Editor Mode and verifying workspace discovery...\n";
    Assets::Initialise(device.Get(), queue.Get(), AssetOperatingMode::Editor);
    assert(Assets::IsInitialised());
    assert(Assets::GetOperatingMode() == AssetOperatingMode::Editor);
    assert(!Assets::GetDirectoryEntries().empty());
    assert(Assets::FindDirectoryEntry("entities/character.mesh") != nullptr);
    assert(Assets::FindDirectoryEntry("environment/terrain/garsdale.trn") != nullptr);
    assert(Assets::FindDirectoryEntry("shaders/StandardPBR.hlsl") != nullptr);
    assert(Assets::FindDirectoryEntry("shared/fonts/spacemono/SpaceMono-Regular.ttf") != nullptr);
    assert(Assets::FindDirectoryEntry("shared/fonts/spacemono/OFL.txt") == nullptr);

    const auto charMeshHandle = Assets::Load<Renderer::Mesh>("resources/entities/character.mesh");
    assert(charMeshHandle.IsValid());
    assert(Assets::Load<Renderer::Mesh>("entities/character.mesh") == charMeshHandle);
    assert(Assets::TryGet(charMeshHandle) != nullptr);
    assert(Assets::TryGet(charMeshHandle)->GetVertexCount() == 729 || device == nullptr);

    const auto stdVsHandle = Assets::LoadShader("StandardPBR.hlsl", "VSMain", Renderer::ShaderStage::Vertex);
    assert(stdVsHandle.IsValid());
    assert(Assets::TryGet(stdVsHandle) != nullptr && Assets::TryGet(stdVsHandle)->GetBufferSize() > 0);
    assert(Assets::LoadShader("source/Shaders/StandardPBR.hlsl", "VSMain", Renderer::ShaderStage::Vertex) == stdVsHandle);

    auto fontBlob = Assets::OpenBinary("shared/fonts/spacemono/SpaceMono-Regular.ttf");
    assert(fontBlob.has_value() && !fontBlob->IsEmpty());

    // On-the-fly material creation, modification, saving, and in-place reload
    const std::filesystem::path tempDiskMat = "resources/shared/materials/__test_temp_hull.mat";
    Renderer::Material tempMat("Temp Hull");
    tempMat.SetRoughness(0.35f);
    tempMat.SetMetallic(1.0f);
    const auto matHandle = Assets::CreateMaterial("shared/materials/__test_temp_hull.mat", std::move(tempMat), true);
    assert(matHandle.IsValid());
    assert(std::filesystem::exists(tempDiskMat));

    Assets::TryGet(matHandle)->SetRoughness(0.85f);
    assert(Assets::Reload("shared/materials/__test_temp_hull.mat"));
    assert(Maths::ApproximatelyEqual(Assets::TryGet(matHandle)->GetRoughness(), 0.35f));
    std::filesystem::remove(tempDiskMat);
    std::cout << "  Passed: Editor discovery, Mesh/Shader caching, BinaryAsset, and live Material Create/Reload verified.\n";

    std::cout << "[Test] Packing .3da archives and verifying Exported Mode resolution without loose files...\n";
    const std::filesystem::path exportedDir = "intermediate/tests_run/exported_pak";
    std::filesystem::remove_all(exportedDir);

    // Pack character.mesh into Meshes01.3da, S3MT material into Materials.3da, and shader bytecode into Shaders.3da
    {
        const MappedFile rawCharMesh("resources/entities/character.mesh");
        assert(rawCharMesh.IsOpen());
        ArchiveWriter meshWriter;
        meshWriter.AddEntry(AssetId::FromPath("entities/character.mesh"), rawCharMesh.Bytes());
        assert(!meshWriter.WriteCategoryArchives(exportedDir, ArchiveCategory::Meshes).empty());

        Renderer::Material cookedSource("Cooked Titanium");
        cookedSource.SetRoughness(0.22f);
        cookedSource.SetMetallic(1.0f);
        const auto s3mtBytes = cookedSource.SerialiseToBinary();
        ArchiveWriter matWriter;
        matWriter.AddEntry(AssetId::FromPath("shared/materials/titanium.mat"), s3mtBytes);
        assert(!matWriter.WriteCategoryArchives(exportedDir, ArchiveCategory::Materials).empty());

        const Renderer::Shader* compiledVs = Assets::TryGet(stdVsHandle);
        assert(compiledVs != nullptr);
        const std::span<const std::byte> vsBytes(
            static_cast<const std::byte*>(compiledVs->GetBufferPointer()),
            compiledVs->GetBufferSize()
        );
        ArchiveWriter shaderWriter;
        const std::string shaderKey = FormatShaderAssetKey("StandardPBR.hlsl", "VSMain", Renderer::ShaderStage::Vertex);
        shaderWriter.AddEntry(AssetId::FromPath(shaderKey), vsBytes);
        assert(!shaderWriter.WriteCategoryArchives(exportedDir, ArchiveCategory::Shaders).empty());
    }

    Assets::Initialise(device.Get(), queue.Get(), AssetOperatingMode::Exported, exportedDir);
    assert(Assets::GetOperatingMode() == AssetOperatingMode::Exported);

    const auto expMesh = Assets::Load<Renderer::Mesh>("entities/character.mesh");
    assert(expMesh.IsValid() && Assets::TryGet(expMesh) != nullptr);

    const auto expMat = Assets::Load<Renderer::Material>("shared/materials/titanium.mat");
    assert(expMat.IsValid() && Assets::TryGet(expMat) != nullptr);
    assert(Maths::ApproximatelyEqual(Assets::TryGet(expMat)->GetRoughness(), 0.22f));
    assert(Maths::ApproximatelyEqual(Assets::TryGet(expMat)->GetMetallic(), 1.0f));

    const auto expVs = Assets::LoadShader("StandardPBR.hlsl", "VSMain", Renderer::ShaderStage::Vertex);
    assert(expVs.IsValid() && Assets::TryGet(expVs) != nullptr && Assets::TryGet(expVs)->GetBufferSize() > 0);

    Assets::Shutdown();
    assert(!Assets::IsInitialised());
    std::filesystem::remove_all(exportedDir);
    std::cout << "  Passed: Exported Mode loaded Mesh, S3MT Material, and Shader purely from .3da archives.\n";

    std::cout << "\n>>> All Engine::Assets Dual-Mode Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
