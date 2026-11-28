// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Assets.h"
#include "Engine/Body.h"
#include "Engine/Character.h"
#include "Engine/Scene.h"
#include "Renderer/RenderBatch.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cassert>
#include <cmath>
#include <iostream>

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

    Assets::Initialise(device.Get(), queue.Get(), AssetOperatingMode::Editor);

    const auto defaultMatHandle  = Assets::Load<Renderer::Material>("shared/materials/default.mat");
    const auto titaniumMatHandle = Assets::Load<Renderer::Material>("shared/materials/titanium.mat");
    const auto charMeshHandle    = Assets::Load<Renderer::Mesh>("entities/character.mesh");

    assert(defaultMatHandle.IsValid());
    assert(titaniumMatHandle.IsValid());
    assert(charMeshHandle.IsValid());

    auto cubePtr = Renderer::Mesh::CreateCube(device.Get());
    assert(cubePtr != nullptr);
    cubePtr->SetName("Cube");
    const auto cubeHandle = Assets::Register<Renderer::Mesh>("builtin/cube.mesh", std::move(*cubePtr), true);
    assert(cubeHandle.IsValid());

    Scene scene("TestHandleScene");
    auto character = scene.CreateBody<Character>(charMeshHandle, "PlayerCharacter");
    assert(character->GetMeshHandle() == charMeshHandle);
    assert(character->GetMaterialHandle() == defaultMatHandle);

    character->SetMaterial(titaniumMatHandle);
    assert(character->GetMaterialHandle() == titaniumMatHandle);
    assert(character->ResolveMaterial() == Assets::TryGet(titaniumMatHandle));
    assert(character->ResolveMaterial()->GetName() == "Titanium");
    assert(std::abs(character->ResolveMaterial()->GetRoughness() - 0.15f) < 1e-5f);
    assert(std::abs(character->ResolveMaterial()->GetMetallic() - 1.0f) < 1e-5f);

    // Verify scene render item collection and RenderQueue O(1) handle resolution
    const auto renderItems = scene.GetRenderItems();
    assert(renderItems.size() == 1u);
    assert(renderItems[0].meshHandle == charMeshHandle);
    assert(renderItems[0].materialHandle == titaniumMatHandle);
    assert(renderItems[0].ResolveMesh() == Assets::TryGet(charMeshHandle));
    assert(renderItems[0].ResolveMaterial() == Assets::TryGet(titaniumMatHandle));

    std::unordered_map<std::string, Renderer::PipelineState> emptyPsos;
    Renderer::PipelineState dummyDefaultPso;
    Renderer::RenderQueue renderQueue;
    renderQueue.Build(renderItems, Maths::Vec3D::Zero(), emptyPsos, dummyDefaultPso, nullptr);
    assert(renderQueue.GetTotalItemCount() == 1u);
    assert(renderQueue.GetOpaqueBatches().size() == 1u);
    assert(renderQueue.GetOpaqueBatches()[0].mesh == Assets::TryGet(charMeshHandle));
    assert(renderQueue.GetOpaqueBatches()[0].material == Assets::TryGet(titaniumMatHandle));

    // Verify Play/Stop SceneSnapshot round-trip preserves asset handles
    const SceneSnapshot snapshot = scene.CaptureSnapshot();
    character->SetMesh(cubeHandle);
    character->SetMaterial(defaultMatHandle);
    assert(character->GetMeshHandle() == cubeHandle);
    assert(character->GetMaterialHandle() == defaultMatHandle);

    scene.RestoreSnapshot(snapshot);
    assert(character->GetMeshHandle() == charMeshHandle);
    assert(character->GetMaterialHandle() == titaniumMatHandle);
    assert(character->ResolveMesh() == Assets::TryGet(charMeshHandle));
    assert(character->ResolveMaterial() == Assets::TryGet(titaniumMatHandle));

    Assets::Shutdown();
    std::cout << "[Test] All Body, RenderItem, RenderQueue, and SceneSnapshot asset handle tests passed.\n";
    return 0;
}
