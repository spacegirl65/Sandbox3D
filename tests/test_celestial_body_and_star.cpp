// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/CelestialBody.h"
#include "Engine/Light.h"
#include "Engine/RigidBody.h"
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

    [[nodiscard]] bool VectorsNear(const Vec3D& a, const Vec3D& b, double tolerance = 1e-8) noexcept
    {
        return (a - b).Length() <= tolerance;
    }

    void TestSolarDefaultsAndPhotometry()
    {
        std::cout << "[Test] Verifying Sol physical defaults, Wien peak, and 1/r^2 solar irradiance...\n";

        auto sol = Star::CreateSol("Sol");
        assert(sol->GetTypeName() == "Star");
        assert(RelativeClose(sol->GetGravitationalParameter(), SolarMu, 1e-14));
        assert(RelativeClose(sol->GetMass(), SolarMass, 1e-12));
        assert(RelativeClose(sol->GetMeanRadius(), SolarRadius, 1e-14));
        assert(RelativeClose(sol->GetLuminosity(), SolarLuminosity, 1e-14));
        assert(RelativeClose(sol->GetLuminosityInSolarUnits(), 1.0, 1e-14));
        assert(RelativeClose(sol->GetEffectiveTemperature(), SolarEffectiveTemperature, 1e-14));
        assert(RelativeClose(sol->GetAxialTilt(), SolarAxialTilt, 1e-14));
        assert(RelativeClose(sol->GetSiderealRotationPeriod(), SolarSiderealRotationPeriod, 1e-14));
        assert(! std::isfinite(sol->GetSphereOfInfluenceRadius()));

        // Surface gravity (~274.2 m/s^2) and photospheric escape speed (~617.5 km/s)
        constexpr double expectedSolarGravity     = SolarMu / (SolarRadius * SolarRadius);
        const double     expectedSolarEscapeSpeed = std::sqrt((2.0 * SolarMu) / SolarRadius);
        assert(RelativeClose(sol->GetSurfaceGravity(), expectedSolarGravity, 1e-12));
        assert(RelativeClose(sol->GetSurfaceEscapeSpeed(), expectedSolarEscapeSpeed, 1e-12));

        // Wien peak wavelength (~502.04 nm) and Stefan-Boltzmann consistency
        constexpr double expectedPeakWavelength = WienDisplacementConstant / SolarEffectiveTemperature;
        assert(RelativeClose(sol->GetPeakWavelengthMetres(), expectedPeakWavelength, 1e-12));
        const double expectedExitance = SolarLuminosity / (4.0 * Pi<double> * SolarRadius * SolarRadius);
        assert(RelativeClose(sol->GetSurfaceRadiantExitance(), expectedExitance, 1e-12));

        // Irradiance at 1 AU (~1361.17 W/m^2) and at Ceres semi-major axis (~2.7675 AU => ~177.72 W/m^2)
        const double irradiance1Au = sol->EvaluateIrradianceAtDistance(AstronomicalUnit);
        assert(RelativeClose(irradiance1Au, TotalSolarIrradianceAt1Au, 2e-3));

        const Vec3D  ceresWorldPos(CeresSemiMajorAxis, 0.0, 0.0);
        const double irradianceCeres = sol->EvaluateIrradianceAtPoint(ceresWorldPos);
        const double expectedRatio   = (AstronomicalUnit * AstronomicalUnit) / (CeresSemiMajorAxis * CeresSemiMajorAxis);
        assert(RelativeClose(irradianceCeres / irradiance1Au, expectedRatio, 1e-12));
        assert(RelativeClose(sol->EvaluateNormalizedSolarIrradianceAtPoint(ceresWorldPos), expectedRatio, 2e-3));

        // Apparent solar angular diameter at 1 AU (~0.533 degrees)
        const double angularDiameter1AuDeg = ToDegrees(sol->EvaluateAngularDiameterAtDistance(AstronomicalUnit));
        assert(angularDiameter1AuDeg > 0.53 && angularDiameter1AuDeg < 0.54);
    }

    void TestCeresCelestialBodyOrbitalSoiAndSpin()
    {
        std::cout << "[Test] Verifying Ceres CelestialBody gravity, Laplace/Hill SOI, and sidereal spin frame...\n";

        auto sol = Star::CreateSol("Sol");

        auto ceres = std::make_shared<CelestialBody>("1 Ceres");
        ceres->SetGravitationalParameter(CeresMu);
        ceres->SetMeanRadius(CeresMeanRadius);
        ceres->SetAxialTilt(CeresAxialTilt);
        ceres->SetSiderealRotationPeriod(CeresSiderealRotationPeriod);

        OrbitState ceresOrbit{};
        ceresOrbit.parentBodyId = sol->GetId();
        ceresOrbit.parentBody   = sol;
        ceresOrbit.elements     = KeplerianOrbitD::FromMeanAnomalyAtEpoch(
            CeresSemiMajorAxis,
            CeresEccentricity,
            CeresInclination,
            CeresLongitudeOfAscendingNode,
            CeresArgumentOfPeriapsis,
            CeresMeanAnomalyAtJ2000,
            0.0,
            SolarMu
        );
        ceres->SetOrbitState(ceresOrbit);

        // Verify Dawn surface gravity (~0.284 m/s^2) and escape speed (~516.4 m/s)
        assert(RelativeClose(ceres->GetSurfaceGravity(), CeresSurfaceGravity, 2e-3));
        assert(ceres->GetSurfaceEscapeSpeed() > 515.0 && ceres->GetSurfaceEscapeSpeed() < 518.0);

        // Verify Laplace SOI (~76,500 km) and eccentric Hill sphere (~209,000 km)
        const double expectedLaplaceSoi = OrbitalMechanics::ComputeLaplaceSphereRadius(
            CeresSemiMajorAxis,
            CeresMu,
            SolarMu
        );
        const double expectedHillSphere = OrbitalMechanics::ComputeHillSphereRadius(
            CeresSemiMajorAxis * (1.0 - CeresEccentricity),
            CeresMu,
            SolarMu
        );
        assert(RelativeClose(ceres->GetSphereOfInfluenceRadius(), expectedLaplaceSoi, 1e-12));
        assert(RelativeClose(ceres->GetHillSphereRadius(), expectedHillSphere, 1e-12));

        // Attach a stationary surface beacon on Ceres's equator and verify sidereal spin advances pose and frame velocity
        ceres->SetPosition(Vec3D(CeresSemiMajorAxis, 0.0, 0.0));
        auto surfaceRover = std::make_shared<RigidBody>("CeresLander");
        Base::SetParent(surfaceRover, ceres, false);
        surfaceRover->SetLocalPosition(Vec3D(CeresEquatorialRadius, 0.0, 0.0));
        surfaceRover->SetLocalLinearVelocity(Vec3D::Zero());

        const Vec3D initialSpinAxis = ceres->GetWorldSpinAxis();
        const Vec3D expectedTangentialVel = ceres->GetFrameAngularVelocity().Cross(
            ceres->GetWorldMatrix().TransformDirection(surfaceRover->GetLocalPosition())
        );
        assert(VectorsNear(surfaceRover->GetVelocity(), expectedTangentialVel, 1e-7));

        // Step one quarter of a Ceres sidereal day (~2.2685 hours)
        const float quarterDaySeconds = static_cast<float>(0.25 * CeresSiderealRotationPeriod);
        ceres->Update(quarterDaySeconds);

        assert(RelativeClose(ceres->GetRotationPhase(), HalfPi<double>, 1e-6));
        assert(VectorsNear(ceres->GetWorldSpinAxis(), initialSpinAxis, 1e-12));

        // Verify analytical bounding sphere fallback matches CeresMeanRadius
        const BoundingSphereD worldSphere = ceres->GetWorldBoundingSphere();
        assert(RelativeClose(worldSphere.radius, CeresMeanRadius, 1e-12));
    }

    void TestActiveSceneStarBindingAndSnapshots()
    {
        std::cout << "[Test] Verifying active Scene Star registration, SunLight sync, and snapshot restoration...\n";

        Scene scene("SolarSystemScene");

        auto sunLight = scene.CreateLight(
            Vec3(0.0f, -1.0f, 0.0f),
            static_cast<float>(SolarEffectiveTemperature),
            1.3f,
            "Sun"
        );
        scene.SetSunLight(sunLight);

        auto sol = scene.CreateBody<Star>("Sol");
        sol->SetPosition(Vec3D::Zero());
        sol->SetSunLight(sunLight);
        assert(scene.GetStar() == sol);

        const Vec3D observerAtCeres(0.0, 0.0, CeresSemiMajorAxis);
        sol->SynchroniseSunLight(observerAtCeres);
        const Vec3 syncedDir = sunLight->GetDirection3();
        assert(std::abs(syncedDir.x) < 1e-5f && std::abs(syncedDir.y) < 1e-5f && std::abs(syncedDir.z - 1.0f) < 1e-5f);

        const SceneSnapshot saved = scene.CaptureSnapshot();

        // Mutate during simulated play session
        sol->SetRotationPhase(1.25);
        sol->SetLuminosityInSolarUnits(2.5);
        sol->SetEffectiveTemperature(4500.0);
        sol->SetSphereOfInfluenceRadius(1.0e15);

        // Restore pre-play snapshot
        scene.RestoreSnapshot(saved);
        assert(scene.GetStar() == sol);
        assert(RelativeClose(sol->GetRotationPhase(), 0.0, 1e-12));
        assert(RelativeClose(sol->GetLuminosity(), SolarLuminosity, 1e-12));
        assert(RelativeClose(sol->GetEffectiveTemperature(), SolarEffectiveTemperature, 1e-12));
        assert(!sol->HasSphereOfInfluenceOverride());
        assert(sol->GetSunLight() == sunLight);
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    TestSolarDefaultsAndPhotometry();
    TestCeresCelestialBodyOrbitalSoiAndSpin();
    TestActiveSceneStarBindingAndSnapshots();

    std::cout << "All CelestialBody and Star unit tests passed successfully.\n";
    return EXIT_SUCCESS;
}
