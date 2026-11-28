// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Engine/AssetHandle.h"
#include "Renderer/Texture.h"

#include <memory>
#include <string>

namespace Sandbox3D::Engine::Terrain
{
    // Encapsulates a landscape surface biome layer using composite BC5/BC7 texture maps
    struct TerrainLayer
    {
        std::string name;
        std::string assetId;            // e.g. "oilpt20"
        std::string albedoHeightPath;   // Logical asset path for BC7 sRGB (RGB = Albedo, A = Height/POM Displacement)
        std::string normalPath;         // Logical asset path for BC5 UNORM (RG = Normal X/Y, Z reconstructed in shader)
        std::string ormPath;            // Logical asset path for BC7 Linear (R = AO, G = Roughness, B = Metallic/Cavity/0)
        float       uvScale{ 0.50f };

        // Shared Engine::Assets handles (populated when Engine::Assets is active)
        AssetHandle<Renderer::Texture> albedoHeightHandle;
        AssetHandle<Renderer::Texture> normalHandle;
        AssetHandle<Renderer::Texture> ormHandle;

        // Standalone GPU texture resources (used when custom TextureResolver or uninitialised fallback is active)
        std::shared_ptr<Renderer::Texture> albedoHeight;
        std::shared_ptr<Renderer::Texture> normal;
        std::shared_ptr<Renderer::Texture> orm;
    };
}

