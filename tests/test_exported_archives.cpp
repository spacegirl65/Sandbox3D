// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/AssetArchive.h"
#include "Engine/Assets.h"
#include "Engine/Character.h"
#include "Engine/Scene.h"
#include "Engine/Terrain/TerrainMesh.h"
#include "Renderer/RenderBatch.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <array>
#include <cassert>
#include <cmath>
#include <crtdbg.h>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string_view>

using Microsoft::WRL::ComPtr;
using namespace Sandbox3D;
using namespace Sandbox3D::Engine;

int main(int argc, char* argv[])
{
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    const std::filesystem::path shippedRoot = (argc > 1)
        ? std::filesystem::path(argv[1])
        : (std::filesystem::current_path() / "intermediate" / "tests_exported_shipped");
    const std::filesystem::path archivesDir = shippedRoot / "archives";

    // Verify DetectDefaultOperatingMode automatically selects Exported mode when resources/ is absent
    assert(Assets::DetectDefaultOperatingMode(shippedRoot) == AssetOperatingMode::Exported);

    // Verify all 10 sorted .3da archive files exist and open cleanly with valid headers/checksums
    constexpr std::array<std::string_view, 10> expectedArchives =
    {
        "Shaders.3da",
        "Materials.3da",
        "Meshes01.3da",
        "Textures01.3da",
        "Terrain01.3da",
        "Physics.3da",
        "Audio01.3da",
        "Fonts.3da",
        "Interface.3da",
        "Scenes.3da"
    };

    for (const std::string_view archiveName : expectedArchives)
    {
        const std::filesystem::path archivePath = archivesDir / archiveName;
        assert(std::filesystem::exists(archivePath));

        ArchiveReader reader;
        assert(reader.Open(archivePath, /* verifyChecksum = */ true));
    }

    // Verify Materials.3da stores stripped 96-byte binary S3MT records (no plain-text paths)
    {
        ArchiveReader matReader;
        assert(matReader.Open(archivesDir / "Materials.3da", true));
        assert(matReader.GetEntryCount() >= 2u);

        const auto titaniumSlice = matReader.Find(AssetId::FromPath("shared/materials/titanium.mat"));
        assert(titaniumSlice.has_value());
        assert(titaniumSlice->size() == sizeof(Renderer::MaterialBinaryRecord));
        assert(std::memcmp(titaniumSlice->data(), "S3MT", 4) == 0);
    }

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

    // Boot Engine::Assets strictly in Exported mode against the 10 .3da archives
    Assets::Initialise(device.Get(), queue.Get(), AssetOperatingMode::Exported, shippedRoot / "archives");
    assert(Assets::GetOperatingMode() == AssetOperatingMode::Exported);

    // Verify cooked HLSL shader stages load directly from Shaders.3da without touching source/Shaders
    const auto stdVs = Assets::LoadShader("source/Shaders/StandardPBR.hlsl", "VSMain", Renderer::ShaderStage::Vertex);
    const auto stdPs = Assets::LoadShader("source/Shaders/StandardPBR.hlsl", "PSMain", Renderer::ShaderStage::Pixel);
    const auto ppBloom = Assets::LoadShader("source/Shaders/PostProcess.hlsl", "BloomPrefilterPS", Renderer::ShaderStage::Pixel);
    const auto shadowVs = Assets::LoadShader("source/Shaders/DepthOnlyPass.hlsl", "VSMain", Renderer::ShaderStage::Vertex);
    assert(stdVs.IsValid() && Assets::TryGet(stdVs)->GetBufferSize() > 0);
    assert(stdPs.IsValid() && Assets::TryGet(stdPs)->GetBufferSize() > 0);
    assert(ppBloom.IsValid() && Assets::TryGet(ppBloom)->GetBufferSize() > 0);
    assert(shadowVs.IsValid() && Assets::TryGet(shadowVs)->GetBufferSize() > 0);

    // Verify cooked binary S3MT materials load from Materials.3da
    const auto defaultMat  = Assets::Load<Renderer::Material>("shared/materials/default.mat");
    const auto titaniumMat = Assets::Load<Renderer::Material>("shared/materials/titanium.mat");
    assert(defaultMat.IsValid());
    assert(titaniumMat.IsValid());
    assert(std::abs(Assets::TryGet(titaniumMat)->GetRoughness() - 0.15f) < 1e-5f);
    assert(std::abs(Assets::TryGet(titaniumMat)->GetMetallic() - 1.0f) < 1e-5f);

    // Verify compiled S3DM mesh loads zero-copy from Meshes01.3da
    const auto charMesh = Assets::Load<Renderer::Mesh>("entities/character.mesh");
    assert(charMesh.IsValid() && Assets::TryGet(charMesh)->GetVertexCount() > 0);

    // Verify DDS texture loads from Textures01.3da
    const auto texHandle = Assets::Load<Renderer::Texture>("environment/terrain/textures/uncut_grass_1_normal.dds");
    assert(texHandle.IsValid() && Assets::TryGet(texHandle)->GetWidth() > 0);

    // Verify .trn terrain loads zero-copy from Terrain01.3da via TerrainMesh::GenerateFromFile
    Terrain::TerrainFileHeader trnHeader{};
    const auto trnData = Terrain::TerrainMesh::GenerateFromFile("resources/environment/terrain/garsdale.trn", Maths::Vec3D::Zero(), &trnHeader);
    assert(!trnData.vertices.empty() && trnHeader.vertexCount > 0);

    // Verify Scene + Character + RenderQueue work end-to-end in Exported mode
    Scene exportedScene("ExportedScene");
    auto player = exportedScene.CreateBody<Character>(charMesh, "PlayerCharacter");
    player->SetMaterial(titaniumMat);

    const auto items = exportedScene.GetRenderItems();
    assert(items.size() == 1u);
    std::unordered_map<std::string, Renderer::PipelineState> emptyPsos;
    Renderer::PipelineState dummyDefaultPso;
    Renderer::RenderQueue rq;
    rq.Build(items, Maths::Vec3D::Zero(), emptyPsos, dummyDefaultPso, nullptr);
    assert(rq.GetOpaqueBatches().size() == 1u);
    assert(rq.GetOpaqueBatches()[0].mesh == Assets::TryGet(charMesh));
    assert(rq.GetOpaqueBatches()[0].material == Assets::TryGet(titaniumMat));

    Assets::Shutdown();

    std::cout << "[Test] All 10 sorted .3da archives cooked, mounted, and verified in Exported Mode!\n";
    return 0;
}
