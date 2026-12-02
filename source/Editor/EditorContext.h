// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Engine/AssetId.h"

#include <cstdint>
#include <functional>

namespace Sandbox3D::Engine
{
    class Scene;
}

namespace Sandbox3D::Editor
{
    // ImGui drag-and-drop payload identifiers carrying 64-bit Engine::AssetId values
    inline constexpr const char* AssetDragPayloadMesh     = "S3D_ASSET_MESH";
    inline constexpr const char* AssetDragPayloadMaterial = "S3D_ASSET_MATERIAL";
    inline constexpr const char* AssetDragPayloadTexture  = "S3D_ASSET_TEXTURE";

    // Simulation playback state displayed by the Editor viewport toolbar
    enum class PlayState
    {
        Stopped,
        Playing,
        Paused
    };

    using PlayStateCallback = std::function<void(PlayState)>;

    enum class CreateObjectKind : int
    {
        EmptyObject = 0,
        Body        = 1,
        StaticBody  = 2,
        RigidBody   = 3,
        Character   = 4,
        Star        = 5,
        Planetoid   = 6,
        Camera      = 7,
        Light       = 8
    };

    // Shared simulation/selection state passed by reference across editor panels
    struct EditorContext
    {
        Engine::Scene*  scene{ nullptr };
        uint32_t        selectedObjectId{ 0 };
        Engine::AssetId selectedAssetId{};

        constexpr void SelectObject(uint32_t objectId) noexcept
        {
            selectedObjectId = objectId;
            if (objectId != 0)
            {
                selectedAssetId = {};
            }
        }

        constexpr void SelectAsset(Engine::AssetId assetId) noexcept
        {
            selectedAssetId = assetId;
            if (assetId.IsValid())
            {
                selectedObjectId = 0;
            }
        }

        constexpr void ClearSelection() noexcept
        {
            selectedObjectId = 0;
            selectedAssetId  = {};
        }
    };
}
