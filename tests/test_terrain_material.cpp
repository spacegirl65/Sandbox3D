// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Terrain/TerrainMaterial.h"
#include "Renderer/DxCheck.h"

#include <cassert>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <fstream>
#include <iostream>
#include <vector>
#include <wrl/client.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using namespace Sandbox3D;
using Microsoft::WRL::ComPtr;

int main()
{
    std::cout << "=== Running TerrainMaterial & TerrainLayer Verification ===\n\n";

    std::cout << "[Test] Verifying logical asset path biome layer configuration...\n";
    Engine::Terrain::TerrainMaterial material;
    material.AddPrimaryLayer(Engine::Terrain::TerrainLayer{
        .name             = "Meadow",
        .assetId          = "1",
        .albedoHeightPath = "environment/terrain/textures/uncut_grass_1_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/uncut_grass_1_normal.dds",
        .ormPath          = "environment/terrain/textures/uncut_grass_1_orm.dds"
    });
    material.AddPrimaryLayer(Engine::Terrain::TerrainLayer{
        .name             = "MidSlope",
        .assetId          = "1",
        .albedoHeightPath = "environment/terrain/textures/wild_grass_1_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/wild_grass_1_normal.dds",
        .ormPath          = "environment/terrain/textures/wild_grass_1_orm.dds"
    });
    material.AddPrimaryLayer(Engine::Terrain::TerrainLayer{
        .name             = "Plateau",
        .assetId          = "2",
        .albedoHeightPath = "environment/terrain/textures/wild_grass_2_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/wild_grass_2_normal.dds",
        .ormPath          = "environment/terrain/textures/wild_grass_2_orm.dds"
    });
    material.AddPrimaryLayer(Engine::Terrain::TerrainLayer{
        .name             = "DryThatch",
        .assetId          = "1",
        .albedoHeightPath = "environment/terrain/textures/grass_dried_1_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/grass_dried_1_normal.dds",
        .ormPath          = "environment/terrain/textures/grass_dried_1_orm.dds"
    });
    material.AddPrimaryLayer(Engine::Terrain::TerrainLayer{
        .name             = "RockCliff",
        .assetId          = "1",
        .albedoHeightPath = "environment/terrain/textures/rock_cliff_1_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/rock_cliff_1_normal.dds",
        .ormPath          = "environment/terrain/textures/rock_cliff_1_orm.dds"
    });

    material.AddAlternativeLayer(Engine::Terrain::TerrainLayer{
        .name             = "AltMeadow",
        .assetId          = "2",
        .albedoHeightPath = "environment/terrain/textures/uncut_grass_2_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/uncut_grass_2_normal.dds",
        .ormPath          = "environment/terrain/textures/uncut_grass_2_orm.dds"
    });
    material.AddAlternativeLayer(Engine::Terrain::TerrainLayer{
        .name             = "AltMidSlope",
        .assetId          = "3",
        .albedoHeightPath = "environment/terrain/textures/wild_grass_3_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/wild_grass_3_normal.dds",
        .ormPath          = "environment/terrain/textures/wild_grass_3_orm.dds"
    });
    material.AddAlternativeLayer(Engine::Terrain::TerrainLayer{
        .name             = "AltPlateau",
        .assetId          = "4",
        .albedoHeightPath = "environment/terrain/textures/wild_grass_4_albedo_height.dds",
        .normalPath       = "environment/terrain/textures/wild_grass_4_normal.dds",
        .ormPath          = "environment/terrain/textures/wild_grass_4_orm.dds"
    });

    assert(material.GetPrimaryLayers().size() == 5);
    assert(material.GetAlternativeLayers().size() == 3);
    assert(material.GetTotalLayerCount() == 8);
    assert(Engine::Terrain::TerrainMaterial::RequiredDescriptorCount == 24);
    std::cout << "  Passed: 5 primary and 3 alternative biome layers configured via logical paths.\n";

    std::cout << "[Test] Verifying custom memory-span TextureResolver and SRV staging...\n";
    ComPtr<IDXGIFactory4> factory;
    HR_CHECK(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)));

    ComPtr<IDXGIAdapter1> adapter;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i)
    {
        DXGI_ADAPTER_DESC1 desc;
        adapter->GetDesc1(&desc);
        if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
        {
            continue;
        }
        break;
    }

    if (!adapter)
    {
        std::cout << "  Notice: Hardware GPU not available in test environment, skipping D3D12 load test.\n";
        return 0;
    }

    ComPtr<ID3D12Device> device;
    HR_CHECK(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)));

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> queue;
    HR_CHECK(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue)));

    size_t resolverInvocations = 0;
    material.SetTextureResolver([&resolverInvocations](
        ID3D12Device* dev,
        ID3D12GraphicsCommandList* cmdList,
        std::string_view logicalPath,
        std::vector<ComPtr<ID3D12Resource>>& outStagingBuffers) -> std::shared_ptr<Renderer::Texture>
    {
        ++resolverInvocations;
        const std::string diskPath = "resources/" + std::string(logicalPath);
        std::ifstream stream(diskPath, std::ios::binary | std::ios::ate);
        if (!stream.is_open())
        {
            return nullptr;
        }
        std::vector<std::byte> bytes(static_cast<size_t>(stream.tellg()));
        stream.seekg(0, std::ios::beg);
        stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

        ComPtr<ID3D12Resource> staging;
        auto tex = Renderer::Texture::LoadFromDdsMemory(dev, cmdList, bytes, staging, logicalPath);
        if (tex)
        {
            outStagingBuffers.push_back(staging);
        }
        return tex;
    });

    const bool success = material.Load(device.Get(), queue.Get());
    assert(success);
    assert(material.IsLoaded());
    assert(material.GetLoadedTextureCount() == 24);
    assert(resolverInvocations == 24);

    for (const auto& layer : material.GetPrimaryLayers())
    {
        assert(layer.albedoHeight != nullptr);
        assert(layer.normal != nullptr);
        assert(layer.orm != nullptr);
    }

    for (const auto& layer : material.GetAlternativeLayers())
    {
        assert(layer.albedoHeight != nullptr);
        assert(layer.normal != nullptr);
        assert(layer.orm != nullptr);
    }

    std::cout << "  Passed: All 24 composite biome textures resolved via TextureResolver and staged into SRV heap.\n";
    std::cout << "\n>>> All TerrainMaterial Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
