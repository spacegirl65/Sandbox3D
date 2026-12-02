// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/AssetArchive.h"
#include "Engine/Assets.h"
#include "Engine/Character.h"
#include "Engine/Planetoid.h"
#include "Engine/RigidBody.h"
#include "Engine/Scene.h"
#include "Engine/SceneSerialiser.h"
#include "Engine/Star.h"
#include "Engine/StaticBody.h"
#include "Maths/Maths.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

using namespace Sandbox3D::Engine;
using namespace Sandbox3D::Maths;
using namespace Sandbox3D::Maths::PhysicalConstants;

namespace
{
    [[nodiscard]] bool RelativeClose(double actual, double expected, double relativeTolerance = 1e-7) noexcept
    {
        const double scale = std::max(1.0, std::max(std::abs(actual), std::abs(expected)));
        return std::abs(actual - expected) <= relativeTolerance * scale;
    }

    [[nodiscard]] bool VectorsRelativeNear(const Vec3D& a, const Vec3D& b, double relativeTolerance = 1e-12) noexcept
    {
        const double scale = std::max(1.0, std::max(a.Length(), b.Length()));
        return (a - b).Length() <= relativeTolerance * scale;
    }

    [[nodiscard]] PlanetoidParameters MakeCeresParameters(const std::shared_ptr<CelestialBody>& centralStar)
    {
        PlanetoidParameters params{};
        params.name                          = "1 Ceres";
        params.gravitationalParameter        = CeresMu;
        params.triaxialRadii                 = Vec3D(CeresEquatorialRadius, CeresPolarRadius, CeresEquatorialRadius);
        params.meanRadius                    = CeresMeanRadius;
        params.axialTiltRadians              = CeresAxialTilt;
        params.siderealRotationPeriodSeconds = CeresSiderealRotationPeriod;
        params.surfaceSeed                   = 0x315F4345524553ull;
        params.geometricAlbedo               = CeresGeometricAlbedo;
        params.bondAlbedo                    = 0.034;
        params.surfaceTintColour             = Vec3(0.46f, 0.45f, 0.43f);
        params.centralBody                   = centralStar;

        if (centralStar)
        {
            params.orbitElements = KeplerianOrbitD::FromMeanAnomalyAtEpoch(
                CeresSemiMajorAxis,
                CeresEccentricity,
                CeresInclination,
                CeresLongitudeOfAscendingNode,
                CeresArgumentOfPeriapsis,
                CeresMeanAnomalyAtJ2000,
                0.0,
                centralStar->GetGravitationalParameter()
            );
        }
        return params;
    }

    void TestKeplerianScenePropagationAndSnapshots()
    {
        std::cout << "[Test] Verifying hierarchical Keplerian OrbitState propagation in Scene::UpdateObjects...\n";

        Scene scene("SolCeresOrbitalScene");

        // Register an orbiter probe BEFORE Ceres to verify order-independent recursive parent-orbit evaluation
        auto dawnProbe = scene.CreateBody<RigidBody>("DawnOrbiter");

        auto sol   = scene.CreateBody<Star>("Sol");
        auto ceres = Planetoid::Create(MakeCeresParameters(sol));
        scene.AddBody(ceres);

        constexpr double dawnOrbitRadiusMetres = CeresEquatorialRadius + 385000.0;
        OrbitState dawnOrbit{};
        dawnOrbit.parentBodyId = ceres->GetId();
        dawnOrbit.parentBody   = ceres;
        dawnOrbit.elements     = KeplerianOrbitD::Circular(
            dawnOrbitRadiusMetres,
            ToRadians(90.0),
            0.0,
            CeresMu
        );
        dawnProbe->SetOrbitState(dawnOrbit);

        // Attach a surface astronaut in Ceres's local rotating reference frame
        auto astronaut = scene.CreateBody<Character>("SurfaceAstronaut");
        Base::SetParent(astronaut, ceres, false);
        astronaut->SetLocalPosition(Vec3D(CeresEquatorialRadius, 0.0, 0.0));

        // Evaluate initial J2000 epoch (t = 0) and capture snapshot
        scene.EvaluateAllOrbits(0.0);
        const Vec3D initialCeresPos = ceres->GetPosition();
        const Vec3D initialCeresVel = ceres->GetVelocity();
        assert(initialCeresPos.Length() > 2.5 * AstronomicalUnit && initialCeresPos.Length() < 3.05 * AstronomicalUnit);

        const SceneSnapshot savedSnapshot = scene.CaptureSnapshot();

        // Advance by 90 Julian days using orbital time-scale warp
        constexpr double stepDays      = 90.0;
        constexpr double totalAdvanceS = stepDays * JulianDaySeconds;
        scene.SetOrbitalTimeScale(totalAdvanceS);

        UpdateContext ctx{};
        ctx.deltaTime = 1.0f;
        ctx.tickIndex = 1;
        scene.UpdateObjects(ctx);

        assert(RelativeClose(scene.GetOrbitalEpoch(), totalAdvanceS, 1e-12));

        // Verify Ceres matches direct analytical Keplerian evaluation (proving zero Euler double-integration drift)
        const StateVectorD expectedCeresState = ceres->GetOrbitState()->elements.EvaluateAtTime(totalAdvanceS);
        assert(VectorsRelativeNear(ceres->GetPosition(), expectedCeresState.position, 1e-14));
        assert(VectorsRelativeNear(ceres->GetVelocity(), expectedCeresState.velocity, 1e-14));

        // Verify Dawn probe simultaneously orbited Ceres relative to Ceres's updated heliocentric state
        const StateVectorD expectedDawnRel = dawnProbe->GetOrbitState()->elements.EvaluateAtTime(totalAdvanceS);
        assert(VectorsRelativeNear(dawnProbe->GetPosition() - ceres->GetPosition(), expectedDawnRel.position, 1e-9));
        assert(VectorsRelativeNear(dawnProbe->GetVelocity() - ceres->GetVelocity(), expectedDawnRel.velocity, 1e-12));

        // Verify full orbital period closure of Ceres returns to initial heliocentric state within ~1e-12 relative (~sub-cm over 2.6B km)
        const double ceresPeriodSeconds = ceres->GetOrbitState()->elements.GetOrbitalPeriod();
        scene.EvaluateAllOrbits(ceresPeriodSeconds);
        assert(VectorsRelativeNear(ceres->GetPosition(), initialCeresPos, 1e-12));
        assert(VectorsRelativeNear(ceres->GetVelocity(), initialCeresVel, 1e-12));

        // Restore pre-play snapshot and verify epoch, time scale, and orbital states return to t = 0
        scene.RestoreSnapshot(savedSnapshot);
        assert(RelativeClose(scene.GetOrbitalEpoch(), 0.0, 1e-12));
        assert(RelativeClose(scene.GetOrbitalTimeScale(), 1.0, 1e-12));
        assert(VectorsRelativeNear(ceres->GetPosition(), initialCeresPos, 1e-14));
        assert(VectorsRelativeNear(ceres->GetVelocity(), initialCeresVel, 1e-14));
    }

    void TestWorld3daBinarySceneSerialisation(const std::filesystem::path& scratchDir)
    {
        std::cout << "[Test] Verifying S3SC binary scene serialisation and World.3da archive round-trip...\n";

        Scene authored("AuthoringSolCeresScene");
        authored.SetOrbitalEpoch(86400.0);
        authored.SetOrbitalTimeScale(3600.0);

        auto camera = authored.CreateObject<Camera>("MainCamera");
        camera->SetPerspective(ToRadians(55.0f), 16.0f / 9.0f, 0.2f, 50000.0f);
        camera->SetLookAt(Vec3D(10.0, 20.0, -30.0), Vec3D(0.0, 0.0, 0.0), Vec3D::Up());
        authored.SetCamera(camera);

        auto sunLight = authored.CreateLight(Vec3(0.0f, -1.0f, 0.0f), 5772.0f, 1.35f, "SunLight");
        authored.SetSunLight(sunLight);

        auto sol = authored.CreateBody<Star>("Sol");
        sol->SetSunLight(sunLight);
        authored.SetStar(sol);

        auto ceres = Planetoid::Create(MakeCeresParameters(sol));
        authored.AddBody(ceres);

        auto earthLike = Planetoid::Create(
            "TerraTest",
            EarthMu,
            Vec3D(EarthMeanRadius, EarthMeanRadius, EarthMeanRadius)
        );
        AtmosphereParameters atmo{};
        atmo.planetParams = Vec4(
            static_cast<float>(EarthMeanRadius),
            static_cast<float>(EarthMeanRadius + 80000.0),
            22.0f,
            25000.0f
        );
        earthLike->SetAtmosphere(atmo);
        authored.AddBody(earthLike);

        auto surfaceBeacon = authored.CreateStaticBody("OccatorBeacon");
        surfaceBeacon->SetSphereCollider(4.5, Vec3D(0.0, 2.0, 0.0));
        Base::SetParent(surfaceBeacon, ceres, false);
        surfaceBeacon->SetLocalPosition(Vec3D(0.0, CeresPolarRadius + 10.0, 0.0));

        auto cargoCrate = authored.CreateBody<RigidBody>("SupplyPod");
        cargoCrate->SetMass(240.0);
        cargoCrate->SetBoxCollider(Vec3D(1.0, 0.75, 1.25));
        cargoCrate->SetApplyInertialFrameForces(true);
        Base::SetParent(cargoCrate, ceres, false);
        cargoCrate->SetLocalPosition(Vec3D(15.0, CeresPolarRadius + 2.0, -8.0));
        cargoCrate->SetLocalLinearVelocity(Vec3D(1.5, 0.0, -0.5));

        auto astronaut = authored.CreateBody<Character>("PlayerAstronaut");
        Base::SetParent(astronaut, ceres, false);
        astronaut->SetLocalPosition(Vec3D(5.0, CeresPolarRadius, 3.0));
        astronaut->SetOrientation(0.75, -0.15);
        authored.SetCharacter(astronaut);

        authored.EvaluateAllOrbits(authored.GetOrbitalEpoch());

        // Save loose .scene file and pack into World.3da
        constexpr std::string_view logicalScenePath = "world/sol_ceres.scene";
        const std::filesystem::path looseSceneFile  = scratchDir / "sol_ceres.scene";
        const std::filesystem::path archivesDir     = scratchDir / "archives";
        std::filesystem::create_directories(archivesDir);

        assert(authored.SaveToFile(looseSceneFile));

        const std::vector<std::byte> binaryPayload = authored.SerialiseToBinary();
        ArchiveWriter worldWriter;
        worldWriter.AddEntry(AssetId::FromPath(logicalScenePath), binaryPayload);
        const auto writtenArchives = worldWriter.WriteCategoryArchives(archivesDir, ArchiveCategory::World);
        assert(writtenArchives.size() == 1u);
        assert(writtenArchives[0].filename() == "World.3da");

        // Verify World.3da opens cleanly with checksum verification and loads through Assets in Exported mode
        ArchiveReader verifyReader;
        assert(verifyReader.Open(writtenArchives[0], true));
        assert(verifyReader.Contains(AssetId::FromPath(logicalScenePath)));

        Assets::Initialise(nullptr, nullptr, AssetOperatingMode::Exported, archivesDir);
        Scene loaded("Placeholder");
        assert(loaded.LoadFromAsset(logicalScenePath));
        Assets::Shutdown();

        // Validate restored scene metadata, primary pointers, hierarchy, physics, and orbital state
        assert(loaded.GetName() == "AuthoringSolCeresScene");
        assert(RelativeClose(loaded.GetOrbitalEpoch(), 86400.0, 1e-12));
        assert(RelativeClose(loaded.GetOrbitalTimeScale(), 3600.0, 1e-12));
        assert(loaded.GetCamera() != nullptr && loaded.GetCamera()->GetName() == "MainCamera");
        assert(loaded.GetCharacter() != nullptr && loaded.GetCharacter()->GetName() == "PlayerAstronaut");
        assert(loaded.GetSunLight() != nullptr && loaded.GetSunLight()->GetName() == "SunLight");
        assert(loaded.GetStar() != nullptr && loaded.GetStar()->GetName() == "Sol");
        assert(loaded.GetStar()->GetSunLight().get() == loaded.GetSunLight());

        const auto loadedCeres = loaded.FindBody<Planetoid>("1 Ceres");
        assert(loadedCeres != nullptr);
        assert(RelativeClose(loadedCeres->GetGravitationalParameter(), CeresMu, 1e-12));
        assert(RelativeClose(loadedCeres->GetMeanRadius(), CeresMeanRadius, 1e-12));
        assert(RelativeClose(loadedCeres->GetEquatorialRadius(), CeresEquatorialRadius, 1e-12));
        assert(RelativeClose(loadedCeres->GetPolarRadius(), CeresPolarRadius, 1e-12));
        assert(!loadedCeres->HasAtmosphere());
        assert(loadedCeres->HasOrbitState());
        assert(loadedCeres->GetOrbitState()->parentBody.lock() == loaded.GetStar());
        assert(VectorsRelativeNear(loadedCeres->GetPosition(), ceres->GetPosition(), 1e-14));

        const auto loadedTerra = loaded.FindBody<Planetoid>("TerraTest");
        assert(loadedTerra != nullptr && loadedTerra->HasAtmosphere());
        assert(RelativeClose(loadedTerra->GetAtmosphereThickness(), 80000.0, 1e-2));

        const auto loadedCargo = loaded.FindBody<RigidBody>("SupplyPod");
        assert(loadedCargo != nullptr);
        assert(loadedCargo->GetParentRaw() == loadedCeres.get());
        assert(RelativeClose(loadedCargo->GetMass(), 240.0, 1e-12));
        assert(loadedCargo->AppliesInertialFrameForces());
        assert(loadedCargo->IsBoxCollider());
        assert(VectorsRelativeNear(loadedCargo->GetLocalLinearVelocity(), Vec3D(1.5, 0.0, -0.5), 1e-9));

        const auto loadedBeacon = loaded.FindBody<StaticBody>("OccatorBeacon");
        assert(loadedBeacon != nullptr && loadedBeacon->IsStatic() && loadedBeacon->IsSphereCollider());
        assert(loadedBeacon->GetParentRaw() == loadedCeres.get());

        // Step the deserialised scene forward one tick to confirm live Keplerian propagation works post-load
        UpdateContext ctx{};
        ctx.deltaTime = 1.0f;
        ctx.tickIndex = 1;
        loaded.UpdateObjects(ctx);
        assert(RelativeClose(loaded.GetOrbitalEpoch(), 86400.0 + 3600.0, 1e-12));
        const StateVectorD postStepState = loadedCeres->GetOrbitState()->elements.EvaluateAtTime(loaded.GetOrbitalEpoch());
        assert(VectorsRelativeNear(loadedCeres->GetPosition(), postStepState.position, 1e-14));
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    const std::filesystem::path scratchDir = std::filesystem::current_path() / "intermediate" / "tests" / "world_serialisation";
    std::filesystem::create_directories(scratchDir);

    TestKeplerianScenePropagationAndSnapshots();
    TestWorld3daBinarySceneSerialisation(scratchDir);

    std::error_code ec;
    std::filesystem::remove_all(scratchDir, ec);

    std::cout << "All Keplerian scene propagation and World.3da serialisation tests passed successfully.\n";
    return EXIT_SUCCESS;
}
