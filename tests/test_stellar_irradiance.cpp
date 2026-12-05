// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/CelestialBody.h"
#include "Engine/Light.h"
#include "Engine/OrbitState.h"
#include "Engine/Planetoid.h"
#include "Engine/Scene.h"
#include "Engine/Star.h"
#include "Maths/Maths.h"
#include "Renderer/Renderer.h"
#include "Renderer/SceneConstantBuffer.h"
#include "Renderer/Shader.h"
#include "Renderer/ShaderCache.h"
#include "Renderer/Shaders.h"

#include <d3d12shader.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

using namespace Sandbox3D::Engine;
using namespace Sandbox3D::Maths;
using namespace Sandbox3D::Maths::PhysicalConstants;
using namespace Sandbox3D::Renderer;

namespace
{
    constexpr double CeresSemiMajorAxisAu  = 2.7675059;
    constexpr double SednaAphelionAu       = 937.0;

    [[nodiscard]] bool RelativeClose(double actual, double expected, double relativeTolerance = 1e-5) noexcept
    {
        const double scale = std::max(1.0, std::max(std::abs(actual), std::abs(expected)));
        return std::abs(actual - expected) <= relativeTolerance * scale;
    }

    void TestConstantBufferLayoutAndRendererState()
    {
        std::cout << "[Test] Verifying SceneConstantBuffer layout and Renderer::StellarPhotometry decoupling...\n";

        static_assert(sizeof(SceneConstantBuffer) == 1696, "SceneConstantBuffer size mismatch");
        static_assert(offsetof(SceneConstantBuffer, stellarIrradianceParams) == 1648, "stellarIrradianceParams offset mismatch");
        static_assert(offsetof(SceneConstantBuffer, stellarDirectionAndFlags) == 1664, "stellarDirectionAndFlags offset mismatch");
        static_assert(offsetof(SceneConstantBuffer, stellarChromaticity) == 1680, "stellarChromaticity offset mismatch");

        StellarPhotometry defaultPhotometry{};
        assert(!defaultPhotometry.hasActiveStar);
        assert(RelativeClose(defaultPhotometry.irradianceWm2, TotalSolarIrradianceAt1Au, 1e-4));
        assert(RelativeClose(defaultPhotometry.normalizedIrradiance, 1.0, 1e-5));
        assert(RelativeClose(defaultPhotometry.distanceAu, 1.0, 1e-5));

        Renderer primaryRenderer;
        Renderer viewportRenderer;

        StellarPhotometry ceresPhotometry{};
        ceresPhotometry.directionToStar      = Vec3(-1.0f, 0.0f, 0.0f);
        ceresPhotometry.irradianceWm2        = 177.72f;
        ceresPhotometry.normalizedIrradiance = 0.13056f;
        ceresPhotometry.angularRadiusRad     = 0.001681f;
        ceresPhotometry.distanceAu           = static_cast<float>(CeresSemiMajorAxisAu);
        ceresPhotometry.effectiveTemperatureK = 5772.0f;
        ceresPhotometry.chromaticityRgb      = Vec3(1.0f, 0.95f, 0.90f);
        ceresPhotometry.hasActiveStar        = true;

        primaryRenderer.SetStellarPhotometry(ceresPhotometry);
        viewportRenderer.CopyEnvironmentSettingsFrom(primaryRenderer);

        const StellarPhotometry& copied = viewportRenderer.GetStellarPhotometry();
        assert(copied.hasActiveStar);
        assert(RelativeClose(copied.irradianceWm2, 177.72, 1e-5));
        assert(RelativeClose(copied.normalizedIrradiance, 0.13056, 1e-5));
        assert(RelativeClose(copied.distanceAu, CeresSemiMajorAxisAu, 1e-5));
    }

    void TestHeliocentricInverseSquarePhotometryAcrossSolarSystem()
    {
        std::cout << "[Test] Verifying double-precision 1/r^2 stellar photometry at 1 AU, Ceres (2.77 AU), and Sedna (937 AU)...\n";

        Scene scene("SolarSystemPhotometry");

        // Without an active Star, Scene returns 1-AU fallback photometry with hasActiveStar == false
        const StellarPhotometry fallback = scene.EvaluateStellarPhotometry(Vec3D(AuToMetres(5.2), 0.0, 0.0));
        assert(!fallback.hasActiveStar);
        assert(RelativeClose(fallback.normalizedIrradiance, 1.0, 1e-5));

        auto sol = Star::CreateSol("Sol");
        sol->SetPosition(Vec3D::Zero());
        scene.AddBody(sol);
        scene.SetStar(sol);

        // 1.0 AU along +X on the ecliptic plane (y = 0)
        const Vec3D earthPos(AstronomicalUnit, 0.0, 0.0);
        const StellarPhotometry at1Au = scene.EvaluateStellarPhotometry(earthPos);
        const double expected1AuFlux  = SolarLuminosity / (4.0 * Pi<double> * AstronomicalUnit * AstronomicalUnit);
        assert(at1Au.hasActiveStar);
        assert(RelativeClose(at1Au.irradianceWm2, expected1AuFlux, 1e-5));
        assert(RelativeClose(at1Au.normalizedIrradiance, expected1AuFlux / TotalSolarIrradianceAt1Au, 1e-5));
        assert(std::abs(at1Au.normalizedIrradiance - 1.0f) < 0.001f);
        assert(RelativeClose(at1Au.angularRadiusRad, std::asin(SolarRadius / AstronomicalUnit), 1e-5));
        assert(RelativeClose(at1Au.distanceAu, 1.0, 1e-5));
        assert(std::abs(at1Au.directionToStar.x - (-1.0f)) < 1e-6f);
        assert(std::abs(at1Au.directionToStar.y) < 1e-6f);
        assert(std::abs(at1Au.directionToStar.z) < 1e-6f);

        // 1 Ceres semi-major axis (2.7675059 AU) in the ecliptic plane
        const double ceresDistMetres = AuToMetres(CeresSemiMajorAxisAu);
        const Vec3D ceresPos(0.0, 0.0, ceresDistMetres);
        const StellarPhotometry atCeres = scene.EvaluateStellarPhotometry(ceresPos);
        const double expectedCeresRatio = 1.0 / (CeresSemiMajorAxisAu * CeresSemiMajorAxisAu);
        const double expectedCeresFlux  = expected1AuFlux * expectedCeresRatio;
        const double expectedCeresRad   = std::asin(SolarRadius / ceresDistMetres);

        assert(atCeres.hasActiveStar);
        assert(RelativeClose(atCeres.irradianceWm2, expectedCeresFlux, 1e-5));
        assert(RelativeClose(atCeres.normalizedIrradiance, at1Au.normalizedIrradiance * expectedCeresRatio, 1e-5));
        assert(RelativeClose(atCeres.normalizedIrradiance, 0.1305635, 1e-3));
        assert(RelativeClose(atCeres.angularRadiusRad, expectedCeresRad, 1e-5));
        assert(RelativeClose(atCeres.distanceAu, CeresSemiMajorAxisAu, 1e-5));
        assert(std::abs(atCeres.directionToStar.z - (-1.0f)) < 1e-6f);

        // Sedna aphelion (937.0 AU) below the ecliptic plane (sun vector has positive +Y from observer!)
        const Vec3D sednaDir        = Vec3D(0.64, -0.48, 0.60).Normalised();
        const Vec3D sednaPos        = sednaDir * AuToMetres(SednaAphelionAu);
        const double sednaDistMetres = sednaPos.Length();
        const double sednaDistAu     = MetresToAu(sednaDistMetres);
        assert(RelativeClose(sednaDistAu, SednaAphelionAu, 1e-12));

        const StellarPhotometry atSedna = scene.EvaluateStellarPhotometry(sednaPos);
        const double expectedSednaFlux  = SolarLuminosity / (4.0 * Pi<double> * sednaDistMetres * sednaDistMetres);
        const Vec3D expectedDirToSol    = (-sednaPos).Normalised();

        assert(atSedna.hasActiveStar);
        assert(RelativeClose(atSedna.irradianceWm2, expectedSednaFlux, 1e-5));
        assert(RelativeClose(atSedna.normalizedIrradiance, expectedSednaFlux / TotalSolarIrradianceAt1Au, 1e-5));
        assert(atSedna.normalizedIrradiance < 2.0e-6f && atSedna.normalizedIrradiance > 1.0e-6f);
        assert(RelativeClose(atSedna.distanceAu, SednaAphelionAu, 1e-4));
        assert(std::abs(atSedna.directionToStar.x - static_cast<float>(expectedDirToSol.x)) < 1e-5f);
        assert(std::abs(atSedna.directionToStar.y - static_cast<float>(expectedDirToSol.y)) < 1e-5f);
        assert(std::abs(atSedna.directionToStar.z - static_cast<float>(expectedDirToSol.z)) < 1e-5f);
        assert(atSedna.directionToStar.y > 0.4f);
    }

    void TestObserverIndependentLightDataAndPlanckianChromaticity()
    {
        std::cout << "[Test] Verifying observer-independent heliocentric GpuLight generation and Planckian tinting...\n";

        Scene scene("DualObserverLighting");
        auto sol = Star::CreateSol("Sol");
        sol->SetPosition(Vec3D::Zero());
        scene.AddBody(sol);
        scene.SetStar(sol);

        // Implicit primary directional GpuLight synthesised when Scene has an active Star and no DirectionalLight
        {
            const auto implicitLights = scene.GetLightData(Vec3D(AstronomicalUnit, 0.0, 0.0));
            assert(implicitLights.size() == 1u);
            const uint32_t packed = std::bit_cast<uint32_t>(implicitLights[0].direction.w);
            assert((packed & 0xFu) == static_cast<uint32_t>(LightType::Directional));
            assert(std::abs(implicitLights[0].direction.x - 1.0f) < 1e-6f);
            assert(std::abs(implicitLights[0].direction.y) < 1e-6f);
            assert(std::abs(implicitLights[0].direction.z) < 1e-6f);
        }

        // Explicit Sun DirectionalLight preserves authored orientation while per-observer GetLightData emits exact heliocentric rays
        const Vec3 authoredEditorDir = Vec3(0.0f, -1.0f, 0.0f);
        auto sunLight = scene.CreateLight(authoredEditorDir, 5772.0f, 1.30f, "Sun");
        scene.SetSunLight(sunLight);
        sol->SetSunLight(sunLight);

        const auto playLights = scene.GetLightData(Vec3D(AuToMetres(CeresSemiMajorAxisAu), 0.0, 0.0));
        assert(playLights.size() == 1u);
        assert(std::abs(playLights[0].direction.x - 1.0f) < 1e-6f);
        assert(std::abs(playLights[0].direction.y) < 1e-6f);

        const auto editorLights = scene.GetLightData(Vec3D(0.0, -AuToMetres(1.5), 0.0));
        assert(editorLights.size() == 1u);
        assert(std::abs(editorLights[0].direction.y - (-1.0f)) < 1e-6f);
        assert(std::abs(editorLights[0].direction.x) < 1e-6f);

        // Authored Light entity rotation was NOT mutated by observer queries
        const Vec3 postQueryDir = sunLight->GetDirection3();
        assert(std::abs(postQueryDir.y - (-1.0f)) < 1e-5f);

        // Hiding the explicit Sun Light suppresses direct sunlight cleanly
        sunLight->SetVisible(false);
        assert(scene.GetLightData(Vec3D(AstronomicalUnit, 0.0, 0.0)).empty());
        sunLight->SetVisible(true);

        // Planckian chromaticity shift from cool M-dwarf (3200 K) to hot B/A star (12000 K)
        sol->SetEffectiveTemperature(3200.0);
        const StellarPhotometry coolStar = scene.EvaluateStellarPhotometry(Vec3D(AstronomicalUnit, 0.0, 0.0));
        assert(coolStar.chromaticityRgb.x > coolStar.chromaticityRgb.z);

        sol->SetEffectiveTemperature(12000.0);
        const StellarPhotometry hotStar = scene.EvaluateStellarPhotometry(Vec3D(AstronomicalUnit, 0.0, 0.0));
        assert(hotStar.chromaticityRgb.z > hotStar.chromaticityRgb.x);
    }

    void TestEccentricKeplerianOrbitIrradianceVariation()
    {
        std::cout << "[Test] Verifying perihelion vs aphelion inverse-square irradiance along an eccentric Keplerian orbit...\n";

        Scene scene("EccentricAsteroidIrradiance");
        auto sol = Star::CreateSol("Sol");
        sol->SetPosition(Vec3D::Zero());
        scene.AddBody(sol);
        scene.SetStar(sol);

        PlanetoidParameters params{};
        params.name                   = "EccentricWorld";
        params.meanRadius             = 469700.0;
        params.gravitationalParameter = 6.26325e10;
        auto body = Planetoid::Create(params);

        constexpr double semiMajorAxisMetres = AuToMetres(2.5);
        constexpr double eccentricity        = 0.25;

        OrbitState orbit{};
        orbit.enabled       = true;
        orbit.parentBody    = sol;
        orbit.parentBodyId  = sol->GetId();
        orbit.elements      = KeplerianOrbitD::FromMeanAnomalyAtEpoch(
            semiMajorAxisMetres,
            eccentricity,
            0.18,
            0.42,
            0.95,
            0.0,
            0.0,
            SolarMu
        );
        orbit.elementsDirty = true;
        orbit.stateDirty    = true;
        body->SetOrbitState(orbit);
        scene.AddBody(body);

        // Perihelion at epoch t = 0 (M0 = 0): r_p = a * (1 - e)
        scene.EvaluateAllOrbits(0.0);
        const StellarPhotometry periPhotometry = scene.EvaluateStellarPhotometry(body->GetPosition());

        // Aphelion at half orbital period t = T / 2: r_a = a * (1 + e)
        const double halfPeriodSeconds = 0.5 * orbit.elements.GetOrbitalPeriod();
        scene.EvaluateAllOrbits(halfPeriodSeconds);
        const StellarPhotometry aphPhotometry = scene.EvaluateStellarPhotometry(body->GetPosition());

        const double expectedFluxRatio = ((1.0 + eccentricity) / (1.0 - eccentricity)) * ((1.0 + eccentricity) / (1.0 - eccentricity));
        const double measuredFluxRatio = static_cast<double>(periPhotometry.irradianceWm2) / static_cast<double>(aphPhotometry.irradianceWm2);
        assert(RelativeClose(measuredFluxRatio, expectedFluxRatio, 1e-4));
    }

    void CompileAndVerifyShaderStage(std::string_view relativePath, const char* entryPoint, ShaderStage stage)
    {
        Shader shader;
        shader.CompileFromFile(std::filesystem::path(relativePath), entryPoint, stage);
        assert(shader.GetBufferSize() > 0);
    }

    void TestAllHlslShadersAndCbufferReflection()
    {
        std::cout << "[Test] Compiling all HLSL shaders and verifying GPU SceneConstantBuffer reflection offsets...\n";

        ShaderCache::Get().SetCacheDirectory("intermediate/tests/shadercache");

        CompileAndVerifyShaderStage("source/Shaders/StandardPBR.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/StandardPBR.hlsl", "PSMain", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/Sky.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/Sky.hlsl", "PSMain", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "PSMain", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "BloomPrefilterPS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "BloomDownsamplePS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "BloomUpsamplePS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "LuminanceMeterPS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/PostProcess.hlsl", "ExposureAdaptPS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/DepthOnlyPass.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/Unlit.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/Unlit.hlsl", "PSMain", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/EditorSelectionOutline.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/EditorSelectionOutline.hlsl", "SelectionMaskPS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/EditorSelectionOutline.hlsl", "SelectionOutlinePS", ShaderStage::Pixel);
        CompileAndVerifyShaderStage("source/Shaders/Terrain.hlsl", "VSMain", ShaderStage::Vertex);
        CompileAndVerifyShaderStage("source/Shaders/Terrain.hlsl", "PSMain", ShaderStage::Pixel);

        // Embedded fallback shaders in source/Renderer/Shaders.h
        {
            Shader embeddedStdVs;
            Shader embeddedStdPs;
            const std::string stdSrc = std::string(s_embeddedSceneBuffers) + s_embeddedVertexShaderStage + s_embeddedStandardPixelStage;
            embeddedStdVs.CompileFromSource(stdSrc, "EmbeddedStandardPBR.hlsl", "VSMain", ShaderStage::Vertex);
            embeddedStdPs.CompileFromSource(stdSrc, "EmbeddedStandardPBR.hlsl", "PSMain", ShaderStage::Pixel);
            assert(embeddedStdVs.GetBufferSize() > 0 && embeddedStdPs.GetBufferSize() > 0);

            Shader embeddedPostVs;
            Shader embeddedPostPs;
            const std::string postSrc = std::string(s_embeddedSceneBuffers) + s_embeddedPostProcessVertexStage + s_embeddedPostProcessPixelStage;
            embeddedPostVs.CompileFromSource(postSrc, "EmbeddedPostProcess.hlsl", "VSMain", ShaderStage::Vertex);
            embeddedPostPs.CompileFromSource(postSrc, "EmbeddedPostProcess.hlsl", "PSMain", ShaderStage::Pixel);
            assert(embeddedPostVs.GetBufferSize() > 0 && embeddedPostPs.GetBufferSize() > 0);
        }

        // Reflect Sky.hlsl PSMain to prove exact byte-for-byte CPU <-> HLSL SceneConstantBuffer layout parity
        Shader skyPs;
        skyPs.CompileFromFile("source/Shaders/Sky.hlsl", "PSMain", ShaderStage::Pixel);

        ComPtr<ID3D12ShaderReflection> reflection;
        const HRESULT hr = D3DReflect(skyPs.GetBufferPointer(), skyPs.GetBufferSize(), IID_PPV_ARGS(&reflection));
        assert(SUCCEEDED(hr) && reflection != nullptr);

        ID3D12ShaderReflectionConstantBuffer* cbuffer = reflection->GetConstantBufferByName("SceneConstantBuffer");
        assert(cbuffer != nullptr);

        D3D12_SHADER_BUFFER_DESC bufferDesc{};
        assert(SUCCEEDED(cbuffer->GetDesc(&bufferDesc)));
        assert(bufferDesc.Size == sizeof(SceneConstantBuffer));

        auto verifyOffset = [&](const char* varName, size_t expectedOffset)
        {
            ID3D12ShaderReflectionVariable* var = cbuffer->GetVariableByName(varName);
            assert(var != nullptr);
            D3D12_SHADER_VARIABLE_DESC varDesc{};
            assert(SUCCEEDED(var->GetDesc(&varDesc)));
            assert(varDesc.StartOffset == expectedOffset);
            assert(varDesc.Size == sizeof(Vec4));
        };

        verifyOffset("g_stellarIrradianceParams", offsetof(SceneConstantBuffer, stellarIrradianceParams));
        verifyOffset("g_stellarDirectionAndFlags", offsetof(SceneConstantBuffer, stellarDirectionAndFlags));
        verifyOffset("g_stellarChromaticity", offsetof(SceneConstantBuffer, stellarChromaticity));
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif

    try
    {
        TestConstantBufferLayoutAndRendererState();
        TestHeliocentricInverseSquarePhotometryAcrossSolarSystem();
        TestObserverIndependentLightDataAndPlanckianChromaticity();
        TestEccentricKeplerianOrbitIrradianceVariation();
        TestAllHlslShadersAndCbufferReflection();
    }
    catch (const std::exception& ex)
    {
        std::cerr << "[Test Failure] Unhandled exception: " << ex.what() << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "[Test] All heliocentric inverse-square stellar irradiance tests passed!\n";
    return EXIT_SUCCESS;
}
