// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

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

        // Loaded GPU texture resources (pre-assigned or populated via TerrainMaterial::Load)
        std::shared_ptr<Renderer::Texture> albedoHeight;
        std::shared_ptr<Renderer::Texture> normal;
        std::shared_ptr<Renderer::Texture> orm;
    };
}

