// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Maths/Maths.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

using namespace Sandbox3D::Maths;
using namespace Sandbox3D::Maths::PhysicalConstants;

namespace
{
    [[nodiscard]] bool RelativeClose(double actual, double expected, double relativeTolerance = 1e-11) noexcept
    {
        const double scale = std::max(1.0, std::max(std::abs(actual), std::abs(expected)));
        return std::abs(actual - expected) <= relativeTolerance * scale;
    }

    [[nodiscard]] bool VectorsClose(const Vec3D& a, const Vec3D& b, double relativeTolerance = 1e-10) noexcept
    {
        const double scale = std::max(1.0, std::max(a.Length(), b.Length()));
        return (a - b).Length() <= relativeTolerance * scale;
    }

    void TestStumpffContinuity()
    {
        std::cout << "[Test] Verifying Stumpff C(z) and S(z) series continuity across z = 0...\n";

        assert(RelativeClose(OrbitalMechanics::StumpffC(0.0), 0.5, 1e-15));
        assert(RelativeClose(OrbitalMechanics::StumpffS(0.0), 1.0 / 6.0, 1e-15));

        // Verify smooth matching across both positive and negative series splice thresholds
        constexpr double posNear = 0.999e-4;
        constexpr double posFar  = 1.001e-4;
        assert(std::abs(OrbitalMechanics::StumpffC(posNear) - OrbitalMechanics::StumpffC(posFar)) < 1e-8);
        assert(std::abs(OrbitalMechanics::StumpffS(posNear) - OrbitalMechanics::StumpffS(posFar)) < 1e-8);

        constexpr double negNear = -0.999e-4;
        constexpr double negFar  = -1.001e-4;
        assert(std::abs(OrbitalMechanics::StumpffC(negNear) - OrbitalMechanics::StumpffC(negFar)) < 1e-8);
        assert(std::abs(OrbitalMechanics::StumpffS(negNear) - OrbitalMechanics::StumpffS(negFar)) < 1e-8);

        // Analytical check at z = pi^2: C(pi^2) = 2 / pi^2, S(pi^2) = 1 / pi^2
        const double piSq = Pi<double> * Pi<double>;
        assert(RelativeClose(OrbitalMechanics::StumpffC(piSq), 2.0 / piSq, 1e-14));
        assert(RelativeClose(OrbitalMechanics::StumpffS(piSq), 1.0 / piSq, 1e-14));
    }

    void TestCircularAndPolarOrbits()
    {
        std::cout << "[Test] Verifying circular equatorial and polar orbits...\n";

        const KeplerianOrbitD earthCircular = KeplerianOrbitD::Circular(
            AstronomicalUnit,
            0.0,
            0.0,
            SolarMu,
            0.0
        );

        assert(earthCircular.IsCircular());
        assert(earthCircular.IsBound());

        const StateVectorD quarterOrbit = earthCircular.EvaluateAtTime(0.25 * earthCircular.GetOrbitalPeriod());
        assert(VectorsClose(quarterOrbit.position, Vec3D(0.0, 0.0, AstronomicalUnit), 1e-11));
        assert(VectorsClose(quarterOrbit.velocity, quarterOrbit.CircularVelocity(SolarMu), 1e-11));
        assert(VectorsClose(quarterOrbit.EscapeVelocity(SolarMu), quarterOrbit.velocity * std::sqrt(2.0), 1e-11));

        const KeplerianOrbitD recoveredCircular = KeplerianOrbitD::FromStateVector(
            quarterOrbit,
            SolarMu,
            0.25 * earthCircular.GetOrbitalPeriod()
        );
        assert(recoveredCircular.IsCircular());
        assert(RelativeClose(recoveredCircular.semiMajorAxis, AstronomicalUnit, 1e-11));

        const StateVectorD reconstructedQuarter = recoveredCircular.EvaluateAtTime(0.25 * earthCircular.GetOrbitalPeriod());
        assert(VectorsClose(reconstructedQuarter.position, quarterOrbit.position, 1e-10));
        assert(VectorsClose(reconstructedQuarter.velocity, quarterOrbit.velocity, 1e-10));

        // 90-degree polar circular orbit around Ceres at 1,000 km orbital radius
        constexpr double polarRadius = 1.0e6;
        const KeplerianOrbitD ceresPolar = KeplerianOrbitD::Circular(
            polarRadius,
            HalfPi<double>,
            0.0,
            CeresMu,
            0.0
        );

        const StateVectorD overNorthPole = ceresPolar.EvaluateAtTime(0.25 * ceresPolar.GetOrbitalPeriod());
        assert(VectorsClose(overNorthPole.position, Vec3D(0.0, polarRadius, 0.0), 1e-11));
    }

    void TestCeresHeliocentricOrbit()
    {
        std::cout << "[Test] Verifying 1 Ceres J2000 heliocentric orbit (~2.77 AU, e = 0.0758, i = 10.59 deg)...\n";

        const KeplerianOrbitD ceresOrbit = KeplerianOrbitD::FromMeanAnomalyAtEpoch(
            CeresSemiMajorAxis,
            CeresEccentricity,
            CeresInclination,
            CeresLongitudeOfAscendingNode,
            CeresArgumentOfPeriapsis,
            CeresMeanAnomalyAtJ2000,
            0.0,
            SolarMu
        );

        assert(ceresOrbit.IsElliptical());
        assert(ceresOrbit.IsBound());

        // Ceres orbital period should be ~4.60 Julian years
        const double periodYears = ceresOrbit.GetOrbitalPeriod() / JulianYearSeconds;
        assert(periodYears > 4.59 && periodYears < 4.62);

        // Verify perifocal-to-inertial matrix is an exact proper SO(3) rotation (orthonormal with det == +1)
        const Mat3x3D perifocalMatrix = ceresOrbit.GetPerifocalToInertialMatrix();
        assert(RelativeClose(perifocalMatrix.Determinant(), 1.0, 1e-14));
        const Mat3x3D shouldBeIdentity = perifocalMatrix * perifocalMatrix.Transposed();
        assert(shouldBeIdentity == Mat3x3D::Identity());

        // Verify local perifocal XZ vector transformed by M matches analytical PositionAtTrueAnomaly
        constexpr double sampleNu = 1.15;
        const double sampleRadius = ceresOrbit.RadiusAtTrueAnomaly(sampleNu);
        const Vec3D localPerifocalPos(sampleRadius * std::cos(sampleNu), 0.0, sampleRadius * std::sin(sampleNu));
        const Vec3D transformedPos = perifocalMatrix.TransformVector(localPerifocalPos);
        assert(VectorsClose(transformedPos, ceresOrbit.PositionAtTrueAnomaly(sampleNu), 1e-13));

        // Verify agreement between anomaly-based state and Universal Variable propagation at J2000 and +600 days
        constexpr double testEpoch = 600.0 * JulianDaySeconds;
        const double nuAtEpoch = ceresOrbit.TrueAnomalyAtTime(testEpoch);
        const StateVectorD analyticalState = ceresOrbit.StateAtTrueAnomaly(nuAtEpoch);
        const StateVectorD universalState  = ceresOrbit.EvaluateAtTime(testEpoch);
        assert(VectorsClose(analyticalState.position, universalState.position, 1e-11));
        assert(VectorsClose(analyticalState.velocity, universalState.velocity, 1e-11));

        // Verify StateVector -> KeplerianOrbit -> StateVector round-trip fidelity at Main Belt distances
        const KeplerianOrbitD recoveredCeres = KeplerianOrbitD::FromStateVector(universalState, SolarMu, testEpoch);
        assert(RelativeClose(recoveredCeres.semiMajorAxis, ceresOrbit.semiMajorAxis, 1e-11));
        assert(RelativeClose(recoveredCeres.eccentricity, ceresOrbit.eccentricity, 1e-11));
        assert(RelativeClose(recoveredCeres.inclination, ceresOrbit.inclination, 1e-11));
        assert(RelativeClose(recoveredCeres.longitudeOfAscendingNode, ceresOrbit.longitudeOfAscendingNode, 1e-11));
        assert(RelativeClose(recoveredCeres.argumentOfPeriapsis, ceresOrbit.argumentOfPeriapsis, 1e-11));

        const StateVectorD roundTripState = recoveredCeres.EvaluateAtTime(testEpoch);
        assert(VectorsClose(roundTripState.position, universalState.position, 1e-10));
        assert(VectorsClose(roundTripState.velocity, universalState.velocity, 1e-10));

        // Verify multi-century closure (100 full revolutions of Ceres around Sol)
        const StateVectorD j2000State = ceresOrbit.EvaluateAtTime(0.0);
        const StateVectorD centuryLater = j2000State.PropagateKeplerian(SolarMu, 100.0 * ceresOrbit.GetOrbitalPeriod());
        assert(VectorsClose(centuryLater.position, j2000State.position, 1e-11));
        assert(VectorsClose(centuryLater.velocity, j2000State.velocity, 1e-11));
    }

    void TestHighEccentricityParabolicAndHyperbolic()
    {
        std::cout << "[Test] Verifying high-eccentricity (e = 0.95), parabolic (e = 1.0), and hyperbolic (e = 1.8) trajectories...\n";

        // High-eccentricity comet / Trans-Neptunian trajectory (periapsis 0.5 AU, apoapsis 19.5 AU -> a = 10 AU, e = 0.95)
        const KeplerianOrbitD highEccOrbit = KeplerianOrbitD::FromApsides(
            AuToMetres(0.5),
            AuToMetres(19.5),
            ToRadians(32.0),
            ToRadians(115.0),
            ToRadians(240.0),
            SolarMu,
            0.0
        );
        assert(RelativeClose(highEccOrbit.eccentricity, 0.95, 1e-13));

        constexpr double cometTime = 180.0 * JulianDaySeconds;
        const StateVectorD cometUniversal = highEccOrbit.EvaluateAtTime(cometTime);
        const StateVectorD cometAnalytical = highEccOrbit.StateAtTrueAnomaly(highEccOrbit.TrueAnomalyAtTime(cometTime));
        assert(VectorsClose(cometUniversal.position, cometAnalytical.position, 1e-10));
        assert(VectorsClose(cometUniversal.velocity, cometAnalytical.velocity, 1e-10));

        // Exact parabolic escape trajectory (e = 1.0) around Ceres with 600 km periapsis
        constexpr double parabolicPeriapsis = 6.0e5;
        const KeplerianOrbitD parabolicOrbit = KeplerianOrbitD::Parabolic(
            parabolicPeriapsis,
            ToRadians(25.0),
            ToRadians(40.0),
            ToRadians(90.0),
            CeresMu,
            0.0
        );
        assert(parabolicOrbit.IsParabolic());
        assert(!parabolicOrbit.IsBound());

        constexpr double parabolicTime = 7200.0;
        const StateVectorD paraUniversal = parabolicOrbit.EvaluateAtTime(parabolicTime);
        const StateVectorD paraBarker    = parabolicOrbit.StateAtTrueAnomaly(parabolicOrbit.TrueAnomalyAtTime(parabolicTime));
        assert(VectorsClose(paraUniversal.position, paraBarker.position, 1e-10));
        assert(VectorsClose(paraUniversal.velocity, paraBarker.velocity, 1e-10));
        assert( std::abs(paraUniversal.SpecificEnergy(CeresMu)) < 1e-7);

        const KeplerianOrbitD recoveredParabolic = KeplerianOrbitD::FromStateVector(paraUniversal, CeresMu, parabolicTime);
        assert(recoveredParabolic.IsParabolic());
        const StateVectorD paraRoundTrip = recoveredParabolic.EvaluateAtTime(parabolicTime);
        assert(VectorsClose(paraRoundTrip.position, paraUniversal.position, 1e-9));

        // Retrograde hyperbolic flyby around Ceres via KeplerianOrbitD::Hyperbolic (e = 1.8, r_p = 700 km, i = 135 deg)
        constexpr double hypEccentricity = 1.8;
        constexpr double hypPeriapsis    = 7.0e5;
        const KeplerianOrbitD hyperbolicOrbit = KeplerianOrbitD::Hyperbolic(
            hypPeriapsis,
            hypEccentricity,
            ToRadians(135.0),
            ToRadians(210.0),
            ToRadians(55.0),
            CeresMu,
            0.0
        );
        assert(hyperbolicOrbit.IsHyperbolic());
        assert(!hyperbolicOrbit.IsBound());
        assert(RelativeClose(hyperbolicOrbit.GetPeriapsisDistance(), hypPeriapsis, 1e-13));

        // Verify HyperbolicFromExcessVelocity reproduces identical conic geometry and outgoing v_infinity vector
        const Vec3D expectedVInf = hyperbolicOrbit.GetHyperbolicExcessVelocity();
        const KeplerianOrbitD hyperbolicFromVInf = KeplerianOrbitD::HyperbolicFromExcessVelocity(
            hypPeriapsis,
            expectedVInf.Length(),
            ToRadians(135.0),
            ToRadians(210.0),
            ToRadians(55.0),
            CeresMu,
            0.0
        );
        assert(RelativeClose(hyperbolicFromVInf.semiMajorAxis, hyperbolicOrbit.semiMajorAxis, 1e-13));
        assert(RelativeClose(hyperbolicFromVInf.eccentricity, hyperbolicOrbit.eccentricity, 1e-13));
        assert(VectorsClose(hyperbolicFromVInf.GetHyperbolicExcessVelocity(), expectedVInf, 1e-13));

        constexpr double flybyTime = 5400.0;
        const StateVectorD hypUniversal  = hyperbolicOrbit.EvaluateAtTime(flybyTime);
        const StateVectorD hypAnalytical = hyperbolicOrbit.StateAtTrueAnomaly(hyperbolicOrbit.TrueAnomalyAtTime(flybyTime));
        assert(VectorsClose(hypUniversal.position, hypAnalytical.position, 1e-10));
        assert(VectorsClose(hypUniversal.velocity, hypAnalytical.velocity, 1e-10));

        const KeplerianOrbitD recoveredHyperbolic = KeplerianOrbitD::FromStateVector(hypUniversal, CeresMu, flybyTime);
        assert(recoveredHyperbolic.IsHyperbolic());
        const StateVectorD hypRoundTrip = recoveredHyperbolic.EvaluateAtTime(flybyTime);
        assert(VectorsClose(hypRoundTrip.position, hypUniversal.position, 1e-10));
        assert(VectorsClose(hypRoundTrip.velocity, hypUniversal.velocity, 1e-10));
    }

    void TestSpheresOfInfluence()
    {
        std::cout << "[Test] Verifying Hill and Laplace sphere-of-influence radii for 1 Ceres...\n";

        const double ceresHillRadius    = KeplerianOrbitD::HillSphereRadius(CeresSemiMajorAxis, CeresMu, SolarMu);
        const double ceresLaplaceRadius = KeplerianOrbitD::LaplaceSphereRadius(CeresSemiMajorAxis, CeresMu, SolarMu);

        // Ceres Hill sphere at ~2.77 AU is ~228,000 km (~2.28e8 m); patched-conic Laplace SOI is ~76,600 km (~7.66e7 m)
        assert(ceresHillRadius > 2.20e8 && ceresHillRadius < 2.35e8);
        assert(ceresLaplaceRadius > 7.40e7 && ceresLaplaceRadius < 7.90e7);
        assert(ceresHillRadius > CeresMeanRadius * 400.0);

        // Verify unified OrbitalMechanics n-body solver entry points link cleanly as Phase-5 no-op stubs
        NBodyParticleD particles[2] = {
            NBodyParticleD(StateVectorD::Zero(), SolarMu),
            NBodyParticleD(StateVectorD(Vec3D(CeresSemiMajorAxis, 0.0, 0.0), Vec3D::Zero()), CeresMu)
        };
        Vec3D accelerations[2]{};
        OrbitalMechanics::ComputeNBodyAccelerations<double>(particles, accelerations);
        OrbitalMechanics::StepNBodyVelocityVerlet<double>(particles, 1.0);
        OrbitalMechanics::StepNBodyYoshida4<double>(particles, 1.0);
        OrbitalMechanics::StepNBodyAdaptiveRK45<double>(particles, 1.0);
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    std::cout << "=== Running OOP Orbital Mechanics Verification ===\n\n";

    TestStumpffContinuity();
    TestCircularAndPolarOrbits();
    TestCeresHeliocentricOrbit();
    TestHighEccentricityParabolicAndHyperbolic();
    TestSpheresOfInfluence();

    std::cout << "\n>>> All OOP Orbital Mechanics Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
