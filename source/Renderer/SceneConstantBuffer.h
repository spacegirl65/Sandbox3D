// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Maths/Maths.h"

#include "Engine/LightChannel.h"

namespace Sandbox3D::Renderer
{
    using Engine::LightChannel;

    static constexpr uint32_t MaxLights = 16;

    // Direct3D 12 GPU light parameter structure (64 bytes, 16-byte aligned)
    struct GpuLight
    {
        Maths::Vec4 position;     // Position in xyz, and range in w (point/spot)
        Maths::Vec4 direction;    // Direction vector in xyz, and packed type/channels in w
        Maths::Vec4 color;        // Colour in rgb, and intensity in w
        Maths::Vec4 attenuation;  // Attenuation factors (constant, linear, quadratic) in xyz, and spot cosine in w
    };

    // Direct3D 12 Scene Constant Buffer containing transformation matrices, multi-light array, ambient, atmospheric fog, cascaded shadow, physical atmosphere, and astronomical stellar irradiance data
    static constexpr uint32_t MaxCascades = 4;

    // Renderer-agnostic astronomical stellar photometry descriptor evaluated per observer in double precision on the CPU
    struct StellarPhotometry
    {
        Maths::Vec3 directionToStar{ 0.35f, 0.92f, 0.18f };     // Unit direction vector from observer towards stellar centre
        float       irradianceWm2{ 1361.0f };                   // Bolometric inverse-square flux E(r) = L / (4 * pi * r^2) (W / m^2)
        float       normalizedIrradiance{ 1.0f };               // Dimensionless flux relative to 1 AU solar constant (E(r) / 1361.0)
        float       angularRadiusRad{ 0.00465047f };            // Apparent photospheric half-angle arcsin(min(1, R_star / r)) (rad)
        float       distanceAu{ 1.0f };                         // Observer-to-star distance in Astronomical Units (AU)
        float       effectiveTemperatureK{ 5772.0f };           // Stellar photospheric effective temperature T_eff (K)
        Maths::Vec3 chromaticityRgb{ 1.0f, 0.985f, 0.95f };     // Planckian blackbody RGB tint
        bool        hasActiveStar{ false };                     // True when driven by an active astronomical stellar source
    };

    struct SceneConstantBuffer
    {
        Maths::Mat4x4 mvp;                                                        // Combined model-view-projection matrix (64 bytes)
        Maths::Mat4x4 world;                                                      // World transformation matrix (64 bytes)
        Maths::Vec4   ambientColor;                                               // Ambient colour in rgb, and alpha in a (16 bytes)
        Maths::Vec4   fogColor;                                                   // Atmospheric fog colour in rgb, and fog strength in a (16 bytes)
        Maths::Vec4   fogParams;                                                  // Fog parameters (fogStart, fogEnd, fogDensity, reserved) (16 bytes)
        Maths::Vec4   cameraPosition;                                             // High-precision camera world position (xyz) and altitude (w) (16 bytes)
        uint32_t      lightCount{0};                                              // Number of active scene lights (4 bytes)
        uint32_t      isInstanced{0};                                             // Flag indicating 1 if instance buffer is active, or 0 for direct draw (4 bytes)
        uint32_t      objectLightChannels{LightChannel::All};                     // Active lighting channel mask for rendered object (4 bytes)
        uint32_t      padding{0};                                                 // Alignment padding for HLSL constant buffer (4 bytes)
        GpuLight      lights[MaxLights]{};                                        // Active lights array (16 * 64 = 1024 bytes)
        Maths::Mat4x4 shadowViewProj[MaxCascades]{};                              // Cascade light view-projection matrices (4 * 64 = 256 bytes)
        Maths::Vec4   cascadeSplits{};                                            // Cascade split distances (16 bytes)
        Maths::Vec4   shadowParams{};                                             // Shadow parameters (mapSize, invMapSize, biasScale, cascadeCount) (16 bytes)
        Maths::Vec4   rayleighParams{};                                           // Rayleigh scattering parameters: beta_R in rgb, and H_R in w (16 bytes)
        Maths::Vec4   mieParams{};                                                // Mie scattering parameters: beta_M in rgb, and H_M in w (16 bytes)
        Maths::Vec4   ozoneParams{};                                              // Ozone absorption parameters: beta_ozone in rgb, and g in w (16 bytes)
        Maths::Vec4   atmosphereParams{};                                         // Atmosphere geometry: R_planet, R_atm, sunLux, ozoneCenter (16 bytes)
        Maths::Vec4   exposureParams{ 1.0f, 0.0f, 0.0f, 0.0f };                   // Manual exposure, delta time, min exposure, and max exposure (16 bytes)
        Maths::Vec4   adaptationParams{ 0.18f, 1.2f, 0.0f, 0.0f };                // Middle grey, adaptation speed, solar distance AU, and bloom intensity (16 bytes)
        Maths::Vec4   colorGradeParams{ 0.0f, 0.0f, 1.04f, 1.06f };               // White balance temperature, tint, filmic contrast, and saturation (16 bytes)
        Maths::Vec4   opticsParams{ 0.0f, 0.0f, 0.0f, 0.0f };                     // Shadow toe, vignette strength, chromatic aberration, and sensor grain (16 bytes)
        Maths::Vec4   stellarIrradianceParams{ 1361.0f, 1.0f, 0.00465047f, 1.0f }; // Irradiance W/m^2 (x), normalized 1-AU flux (y), angular radius rad (z), distance AU (w) (16 bytes)
        Maths::Vec4   stellarDirectionAndFlags{ 0.35f, 0.92f, 0.18f, 0.0f };      // Unit direction towards star (xyz), and active star flag 1.0/0.0 (w) (16 bytes)
        Maths::Vec4   stellarChromaticity{ 1.0f, 0.985f, 0.95f, 5772.0f };        // Planckian chromaticity RGB (xyz), and effective temperature K (w) (16 bytes)
    };

    static_assert(sizeof(GpuLight) == 64, "GpuLight must be exactly 64 bytes");
    static_assert(sizeof(SceneConstantBuffer) == 1696, "SceneConstantBuffer must be exactly 1696 bytes");

    using ModelViewProjectionBuffer = SceneConstantBuffer;
}

