// Copyright © 2026 spacegirl65. All Rights Reserved.

#ifndef SCENE_BUFFERS_HLSLI
#define SCENE_BUFFERS_HLSLI

struct LightData
{
    float4 position;    // Position in xyz, and range in w
    float4 direction;   // Normalized direction vector in xyz, and light type in w
    float4 color;       // Light colour in rgb, and intensity in w
    float4 attenuation; // Attenuation factors (constant, linear, quadratic) in xyz, and spot cosine in w
};

struct InstanceData
{
    row_major float4x4 mvp;
    row_major float4x4 world;
    float4             colorTint;
    float4             materialParams; // StandardPBR: roughness (x), metallic (y), specular (z), ao (w). Terrain: morphParams
    uint4              textureFlags;   // x: bit 0 = albedo map, bit 1 = normal map, bit 2 = roughness map
};

#define morphParams materialParams

cbuffer SceneConstantBuffer : register(b0)
{
    row_major float4x4 g_mvp;
    row_major float4x4 g_world;
    float4             g_ambientColor;
    float4             g_fogColor;
    float4             g_fogParams;
    float4             g_cameraPosition;
    uint               g_lightCount;
    uint               g_isInstanced;
    uint               g_objectLightChannels;
    uint               g_padding;
    LightData          g_lights[16];
    row_major float4x4 g_shadowViewProj[4];
    float4             g_cascadeSplits;
    float4             g_shadowParams;
    float4             g_rayleighParams;
    float4             g_mieParams;
    float4             g_ozoneParams;
    float4             g_atmosphereParams;
    float4             g_exposureParams;
    float4             g_adaptationParams;
    float4             g_colorGradeParams;
    float4             g_opticsParams;
    float4             g_stellarIrradianceParams; // x: irradiance W/m^2, y: normalized 1-AU flux, z: angular radius rad, w: distance AU
    float4             g_stellarDirectionAndFlags; // xyz: unit direction towards star, w: active star flag (1.0 or 0.0)
    float4             g_stellarChromaticity;     // xyz: Planckian chromaticity RGB, w: effective temperature K
};

StructuredBuffer<InstanceData> g_instances : register(t0);

// Cascaded Directional Shadows depth array resource and comparison sampler
Texture2DArray g_shadowMapArray : register(t28);
SamplerComparisonState g_samplerShadow : register(s2);

// Percentage-Closer Filter (PCF) evaluation across cascaded directional solar shadow map
float EvaluateCascadeSliceShadow(float3 worldPosition, float3 worldNormal, float3 lightDir, int cascadeIndex)
{
    // Slope-scaled normal offset and depth bias evaluating incident surface angle
    const float nDotL = max(dot(worldNormal, lightDir), 0.0f);
    const float sinTheta = sqrt(saturate(1.0f - nDotL * nDotL));
    const float slopeFactor = min(sinTheta / max(nDotL, 0.001f), 4.0f);

    // Normal-offset bias shifts lookup position along the geometric normal proportional to cascade texel footprint
    const float normalOffsetMeters[4] = { 0.04f, 0.16f, 0.60f, 2.20f };
    const float3 biasedWorldPosition = worldPosition + worldNormal * (normalOffsetMeters[cascadeIndex] * sinTheta);

    // Evaluate light clip coordinates (M_LightViewProj[i] with row-vector convention v * M)
    float4 lightClip = mul(float4(biasedWorldPosition, 1.0f), g_shadowViewProj[cascadeIndex]);

    // Homogeneous clip space to shadow map UV coordinates
    float3 shadowCoord = float3(
        lightClip.x * 0.5f + 0.5f,
        -lightClip.y * 0.5f + 0.5f,
        lightClip.z
    );

    // Depth bounds verification
    if (shadowCoord.z < 0.0f || shadowCoord.z > 1.0f)
    {
        return 1.0f;
    }

    // Boundary check within cascade projection
    if (shadowCoord.x < 0.001f || shadowCoord.x > 0.999f || shadowCoord.y < 0.001f || shadowCoord.y > 0.999f)
    {
        return 1.0f;
    }

    // Per-cascade scaled depth bias compensating for larger world-space footprint in distant cascades
    const float cascadeScale = float(cascadeIndex + 1);
    const float bias = (0.00006f + 0.00022f * slopeFactor) * cascadeScale;

    // 4-tap rotated bilinear Percentage-Closer Filter (PCF) with hardware comparison sampling
    const float texelSize = 1.0f / 2048.0f;
    const float2 offsets[4] = {
        float2(-0.7071f, -0.7071f) * texelSize,
        float2( 0.7071f, -0.7071f) * texelSize,
        float2(-0.7071f,  0.7071f) * texelSize,
        float2( 0.7071f,  0.7071f) * texelSize
    };

    float shadow = 0.0f;
    [unroll]
    for (int tap = 0; tap < 4; ++tap)
    {
        shadow += g_shadowMapArray.SampleCmpLevelZero(
            g_samplerShadow,
            float3(shadowCoord.xy + offsets[tap], float(cascadeIndex)),
            shadowCoord.z - bias
        );
    }

    return shadow * 0.25f;
}

float CalculateCascadedShadow(float3 worldPosition, float3 worldNormal, float3 lightDir)
{
    // Radial camera distance corresponding to logarithmic view frustum partition splits
    const float viewDepth = length(worldPosition);

    // Select cascade slice according to logarithmic depth split boundaries
    int cascadeIndex = 3;
    if (viewDepth < g_cascadeSplits.x)
    {
        cascadeIndex = 0;
    }
    else if (viewDepth < g_cascadeSplits.y)
    {
        cascadeIndex = 1;
    }
    else if (viewDepth < g_cascadeSplits.z)
    {
        cascadeIndex = 2;
    }
    else if (viewDepth >= g_cascadeSplits.w)
    {
        return 1.0f; // Beyond maximum macroscopic shadow distance (1,600m)
    }

    float shadow = EvaluateCascadeSliceShadow(worldPosition, worldNormal, lightDir, cascadeIndex);

    // Smooth cascade partition transition blending
    if (cascadeIndex < 3)
    {
        float splitDistance = g_cascadeSplits[cascadeIndex];
        float blendStart = splitDistance * 0.92f;
        if (viewDepth > blendStart)
        {
            float blendFactor = saturate((viewDepth - blendStart) / (splitDistance - blendStart));
            float nextShadow = EvaluateCascadeSliceShadow(worldPosition, worldNormal, lightDir, cascadeIndex + 1);
            shadow = lerp(shadow, nextShadow, blendFactor);
        }
    }
    else
    {
        // Smooth distant fade towards unshadowed illumination at the macroscopic boundary
        float maxDistance = g_cascadeSplits.w;
        float fadeStart = maxDistance - 200.0f;
        if (viewDepth > fadeStart)
        {
            float fadeFactor = saturate((viewDepth - fadeStart) / 200.0f);
            shadow = lerp(shadow, 1.0f, fadeFactor);
        }
    }

    return shadow;
}

// Narkowicz ACES filmic tone reproduction curve fitting ACEScg to display target
float3 AcesFilmicToneMapping(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;

    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// Precise sRGB electro-optical transfer function (EOTF) conversion
float3 LinearToSrgb(float3 linearColor)
{
    float3 srgb;
    srgb.r = (linearColor.r <= 0.0031308f) ? (linearColor.r * 12.92f) : (1.055f * pow(linearColor.r, 1.0f / 2.4f) - 0.055f);
    srgb.g = (linearColor.g <= 0.0031308f) ? (linearColor.g * 12.92f) : (1.055f * pow(linearColor.g, 1.0f / 2.4f) - 0.055f);
    srgb.b = (linearColor.b <= 0.0031308f) ? (linearColor.b * 12.92f) : (1.055f * pow(linearColor.b, 1.0f / 2.4f) - 0.055f);
    return srgb;
}

#endif // SCENE_BUFFERS_HLSLI

