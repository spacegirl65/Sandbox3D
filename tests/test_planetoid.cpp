// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Planetoid.h"
#include "Engine/Scene.h"
#include "Engine/Star.h"
#include "Maths/Maths.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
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
    [[nodiscard]] bool RelativeClose(double actual, double expected, double relativeTolerance = 1e-6) noexcept
    {
        const double scale = std::max(1.0, std::max(std::abs(actual), std::abs(expected)));
        return std::abs(actual - expected) <= relativeTolerance * scale;
    }

    class MockAhunaMonsSurface final : public PlanetoidSurface
    {
    public:
        static constexpr double PeakHeightMetres = 4000.0;

        [[nodiscard]] double SampleElevation(const Vec3D& localUnitDirection) const noexcept override
        {
            // Synthetic 4 km cryovolcanic dome centred on the +X equator
            const double cosAngle = std::max(0.0, localUnitDirection.Normalised().x);
            return PeakHeightMetres * cosAngle * cosAngle;
        }

        void CollectRenderItems(std::vector<Sandbox3D::Renderer::RenderItem>& outItems) const override
        {
            Sandbox3D::Renderer::RenderItem patchItem{};
            patchItem.name      = "CubedSpherePatch0";
            patchItem.isVisible = true;
            outItems.push_back(std::move(patchItem));
        }
    };

    [[nodiscard]] PlanetoidParameters MakeCeresParameters(const std::shared_ptr<CelestialBody>& centralBody)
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
        params.centralBody                   = centralBody;

        if (centralBody && centralBody->GetGravitationalParameter() > 0.0)
        {
            params.orbitElements = KeplerianOrbitD::FromMeanAnomalyAtEpoch(
                CeresSemiMajorAxis,
                CeresEccentricity,
                CeresInclination,
                CeresLongitudeOfAscendingNode,
                CeresArgumentOfPeriapsis,
                CeresMeanAnomalyAtJ2000,
                0.0,
                centralBody->GetGravitationalParameter()
            );
        }

        return params;
    }

    void TestCeresPresetTriaxialGeometryAndPhotometry()
    {
        std::cout << "[Test] Verifying 1 Ceres Planetoid triaxial radii, airless state, equilibrium temperature, and gravity...\n";

        auto sol   = Star::CreateSol("Sol");
        auto ceres = Planetoid::Create(MakeCeresParameters(sol));

        assert(ceres->GetTypeName() == "Planetoid");
        assert(!ceres->HasAtmosphere());
        assert(!ceres->HasSurface());
        assert(ceres->HasOrbitState());

        // Verify Dawn triaxial and volumetric mean radii
        assert(RelativeClose(ceres->GetMeanRadius(), CeresMeanRadius, 1e-12));
        assert(RelativeClose(ceres->GetEquatorialRadius(), CeresEquatorialRadius, 1e-12));
        assert(RelativeClose(ceres->GetPolarRadius(), CeresPolarRadius, 1e-12));
        assert(RelativeClose(ceres->GetMaximumRadius(), CeresEquatorialRadius, 1e-12));

        constexpr double expectedFlattening = (CeresEquatorialRadius - CeresPolarRadius) / CeresEquatorialRadius;
        assert(RelativeClose(ceres->GetPolarFlattening(), expectedFlattening, 1e-12));

        // Verify directional ellipsoid radii along equator (+X, +Z) and north pole (+Y)
        assert(RelativeClose(ceres->EvaluateEllipsoidRadiusInDirection(Vec3D::Right()), CeresEquatorialRadius, 1e-12));
        assert(RelativeClose(ceres->EvaluateEllipsoidRadiusInDirection(Vec3D::Forward()), CeresEquatorialRadius, 1e-12));
        assert(RelativeClose(ceres->EvaluateEllipsoidRadiusInDirection(Vec3D::Up()), CeresPolarRadius, 1e-12));

        // Verify fast-rotator equilibrium temperature at Ceres's 2.7675 AU orbit (~167 K)
        const double solarFluxAtCeres = sol->EvaluateIrradianceAtDistance(CeresSemiMajorAxis);
        const double equilibriumTempK = ceres->EvaluateEquilibriumTemperature(solarFluxAtCeres);
        assert(equilibriumTempK > 164.0 && equilibriumTempK < 171.0);

        // Verify inward Newtonian gravitational acceleration vector at volumetric mean radius
        ceres->SetPosition(Vec3D(CeresSemiMajorAxis, 0.0, 0.0));
        const Vec3D testPoint = ceres->GetPosition() + Vec3D(0.0, CeresMeanRadius, 0.0);
        const Vec3D gravAccel = ceres->EvaluateGravitationalAccelerationAtPoint(testPoint);
        assert(gravAccel.y < 0.0);
        assert(RelativeClose(gravAccel.Length(), CeresSurfaceGravity, 2e-3));

        // Verify fallback bounding sphere uses maximum (equatorial) radius so oblate equator is never clipped
        assert(RelativeClose(ceres->GetWorldBoundingSphere().radius, CeresEquatorialRadius, 1e-12));
    }

    void TestOptionalAtmosphereAndSphericalSurfaceSlot()
    {
        std::cout << "[Test] Verifying optional AtmosphereParameters and PlanetoidSurface spherical terrain slot...\n";

        auto ceres   = Planetoid::Create(MakeCeresParameters(nullptr));
        auto surface = std::make_shared<MockAhunaMonsSurface>();
        ceres->SetAxialTilt(0.0);
        ceres->SetRotationPhase(0.0);
        ceres->SetPosition(Vec3D(1000.0, -2000.0, 3000.0));
        ceres->SetSurface(surface);

        assert(ceres->HasSurface());
        assert(ceres->IsRenderable());

        // Along +X equator, surface radius equals equatorial radius + 4,000 m dome height
        const double expectedPeakRadius = CeresEquatorialRadius + MockAhunaMonsSurface::PeakHeightMetres;
        assert(RelativeClose(ceres->EvaluateSurfaceRadiusInDirection(Vec3D::Right()), expectedPeakRadius, 1e-12));

        // Observer 500 m above the +X dome summit must report +500 m altitude
        constexpr double hoverAltitudeMetres = 500.0;
        const Vec3D      observerWorld       = ceres->GetPosition() + Vec3D(expectedPeakRadius + hoverAltitudeMetres, 0.0, 0.0);
        assert(RelativeClose(ceres->EvaluateAltitudeAboveSurface(observerWorld), hoverAltitudeMetres, 1e-7));

        // Surface patch RenderItems must automatically tag owner = ceres.get() for LCA camera-relative rendering
        const auto surfaceItems = ceres->GetRenderItems();
        assert(surfaceItems.size() == 1);
        assert(surfaceItems[0].owner == ceres.get());

        // Verify optional atmosphere attachment and thickness preservation across radius updates
        auto earthLike = std::make_shared<Planetoid>("EarthLike");
        earthLike->SetMeanRadius(EarthMeanRadius);
        AtmosphereParameters atmo{};
        atmo.planetParams = Vec4(
            static_cast<float>(EarthMeanRadius),
            static_cast<float>(EarthMeanRadius + 60000.0),
            22.0f,
            25000.0f
        );
        earthLike->SetAtmosphere(atmo);
        assert(earthLike->HasAtmosphere());
        assert(RelativeClose(earthLike->GetAtmosphereThickness(), 60000.0, 1e-2));

        constexpr double scaledRadius = 7000000.0;
        earthLike->SetMeanRadius(scaledRadius);
        assert(RelativeClose(earthLike->GetAtmosphereThickness(), 60000.0, 1e-2));
        assert(RelativeClose(earthLike->GetAtmosphereTopRadius(), scaledRadius + 60000.0, 1e-2));

        // Verify direct-parameter Create overload without constructing PlanetoidParameters
        auto vesta = Planetoid::Create(
            "4 Vesta",
            1.728824e10,
            Vec3D(286300.0, 223200.0, 278600.0)
        );
        assert(vesta->GetName() == "4 Vesta");
        assert(RelativeClose(vesta->GetGravitationalParameter(), 1.728824e10, 1e-12));
        assert(RelativeClose(vesta->GetPolarRadius(), 223200.0, 1e-12));
    }

    void TestPlanetoidSceneSnapshotRoundTrip()
    {
        std::cout << "[Test] Verifying Planetoid SceneSnapshot capture and restoration...\n";

        Scene scene("PlanetoidSnapshotScene");
        auto sol     = scene.CreateBody<Star>("Sol");
        auto ceres   = Planetoid::Create(MakeCeresParameters(sol));
        auto surface = std::make_shared<MockAhunaMonsSurface>();
        ceres->SetSurface(surface);
        scene.AddBody(ceres);

        const SceneSnapshot saved = scene.CaptureSnapshot();

        // Mutate during simulated play session
        ceres->SetMeanRadius(100000.0);
        ceres->SetGeometricAlbedo(0.85);
        ceres->SetAtmosphere(AtmosphereParameters{});
        ceres->ClearSurface();

        // Restore pre-play snapshot
        scene.RestoreSnapshot(saved);
        assert(RelativeClose(ceres->GetMeanRadius(), CeresMeanRadius, 1e-12));
        assert(RelativeClose(ceres->GetEquatorialRadius(), CeresEquatorialRadius, 1e-12));
        assert(RelativeClose(ceres->GetPolarRadius(), CeresPolarRadius, 1e-12));
        assert(RelativeClose(ceres->GetGeometricAlbedo(), CeresGeometricAlbedo, 1e-12));
        assert(!ceres->HasAtmosphere());
        assert(ceres->GetSurface() == surface);
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    TestCeresPresetTriaxialGeometryAndPhotometry();
    TestOptionalAtmosphereAndSphericalSurfaceSlot();
    TestPlanetoidSceneSnapshotRoundTrip();

    std::cout << "All Planetoid unit tests passed successfully.\n";
    return EXIT_SUCCESS;
}
