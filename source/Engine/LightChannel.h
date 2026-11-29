// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <array>
#include <cstdint>

namespace Sandbox3D::Engine
{
    // Lighting channel bitmask flags for selective object illumination
    struct LightChannel final
    {
        LightChannel() = delete;

        struct Descriptor
        {
            const char* name;
            uint32_t    bit;
        };

        static constexpr uint32_t None        = 0;
        static constexpr uint32_t Default     = 1 << 0; // General scene meshes, characters, and default objects
        static constexpr uint32_t Terrain     = 1 << 1; // Landscape and terrain geometry
        static constexpr uint32_t All         = 0x0FFFFFFF;

        static constexpr std::array<Descriptor, 2> NamedChannels =
        {{
            { "Default",   Default },
            { "Terrain",   Terrain }
        }};
    };

    inline constexpr uint32_t PackLightTypeAndChannels(uint32_t lightType, uint32_t channels) noexcept
    {
        return (lightType & 0xFu) | ((channels & 0x0FFFFFFFu) << 4u);
    }

    inline constexpr uint32_t UnpackLightType(uint32_t packed) noexcept
    {
        return packed & 0xFu;
    }

    inline constexpr uint32_t UnpackLightChannels(uint32_t packed) noexcept
    {
        return (packed >> 4u) & 0x0FFFFFFFu;
    }
}
