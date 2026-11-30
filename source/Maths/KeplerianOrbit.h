// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Mat3x3.h"
#include "MathsCommon.h"
#include "StateVector.h"
#include "Vec3.h"

#include <iostream>

namespace Sandbox3D::Maths
{
    // Conic trajectory classification for analytical two-body orbital mechanics
    enum class ConicType : uint8_t
    {
        Circular = 0,
        Elliptical,
        Parabolic,
        Hyperbolic
    };

    // Analytical two-body Keplerian conic section parameterised in radians in the engine's Y-up XZ ecliptic frame
    // (+X = reference vernal equinox, +Z = 90-degree prograde longitude, +Y = ecliptic north pole)
    template <std::floating_point T>
    struct _KeplerianOrbit
    {
        T semiMajorAxis{ static_cast<T>(1) };            // Semi-major axis a (m); positive for bound, negative for hyperbolic, infinity for parabolic
        T eccentricity{ static_cast<T>(0) };             // Scalar orbital eccentricity e >= 0
        T inclination{ static_cast<T>(0) };              // Inclination i relative to XZ reference plane [0, pi] (rad)
        T longitudeOfAscendingNode{ static_cast<T>(0) }; // Longitude of ascending node Omega [0, 2*pi) (rad)
        T argumentOfPeriapsis{ static_cast<T>(0) };      // Argument of periapsis omega [0, 2*pi) (rad)
        T periapsisEpoch{ static_cast<T>(0) };           // Time of periapsis passage t_p (s)
        T centralMu{ static_cast<T>(1) };                // Central gravitational parameter mu = G * M (m^3/s^2)
        T semiLatusRectumOverride{ static_cast<T>(0) };  // Explicit semi-latus rectum p = 2 * r_p (m) used when parabolic (e = 1)

        constexpr _KeplerianOrbit() noexcept = default;

        constexpr _KeplerianOrbit(
            T inSemiMajorAxis,
            T inEccentricity,
            T inInclination,
            T inLongitudeOfAscendingNode,
            T inArgumentOfPeriapsis,
            T inPeriapsisEpoch,
            T inCentralMu,
            T inSemiLatusRectumOverride = static_cast<T>(0)
        ) noexcept
            : semiMajorAxis(inSemiMajorAxis)
            , eccentricity(inEccentricity)
            , inclination(inInclination)
            , longitudeOfAscendingNode(inLongitudeOfAscendingNode)
            , argumentOfPeriapsis(inArgumentOfPeriapsis)
            , periapsisEpoch(inPeriapsisEpoch)
            , centralMu(inCentralMu)
            , semiLatusRectumOverride(inSemiLatusRectumOverride)
        {
        }

        // Multi-precision conversion constructor
        template <std::floating_point U>
        constexpr explicit _KeplerianOrbit(const _KeplerianOrbit<U>& other) noexcept
            : semiMajorAxis(static_cast<T>(other.semiMajorAxis))
            , eccentricity(static_cast<T>(other.eccentricity))
            , inclination(static_cast<T>(other.inclination))
            , longitudeOfAscendingNode(static_cast<T>(other.longitudeOfAscendingNode))
            , argumentOfPeriapsis(static_cast<T>(other.argumentOfPeriapsis))
            , periapsisEpoch(static_cast<T>(other.periapsisEpoch))
            , centralMu(static_cast<T>(other.centralMu))
            , semiLatusRectumOverride(static_cast<T>(other.semiLatusRectumOverride))
        {
        }

        // Conic regime queries
        [[nodiscard]] ConicType GetConicType() const noexcept;
        [[nodiscard]] bool IsBound() const noexcept;
        [[nodiscard]] bool IsCircular() const noexcept { return GetConicType() == ConicType::Circular; }
        [[nodiscard]] bool IsElliptical() const noexcept { return GetConicType() == ConicType::Elliptical; }
        [[nodiscard]] bool IsParabolic() const noexcept { return GetConicType() == ConicType::Parabolic; }
        [[nodiscard]] bool IsHyperbolic() const noexcept { return GetConicType() == ConicType::Hyperbolic; }

        // Geometric and dynamical orbital invariants
        [[nodiscard]] T GetSemiLatusRectum() const noexcept;
        [[nodiscard]] T GetPeriapsisDistance() const noexcept;
        [[nodiscard]] T GetApoapsisDistance() const noexcept;
        [[nodiscard]] T GetMeanMotion() const noexcept;
        [[nodiscard]] T GetOrbitalPeriod() const noexcept;
        [[nodiscard]] _Vec3<T> GetHyperbolicExcessVelocity() const noexcept;

        // Perifocal basis vectors and proper SO(3) perifocal-to-inertial rotation matrix (row-vector v * M)
        [[nodiscard]] _Vec3<T> GetPeriapsisDirection() const noexcept;
        [[nodiscard]] _Vec3<T> GetSemiLatusDirection() const noexcept;
        [[nodiscard]] _Vec3<T> GetOrbitNormal() const noexcept;
        [[nodiscard]] _Mat3x3<T> GetPerifocalToInertialMatrix() const noexcept;

        // State evaluation parameterised by true anomaly nu (rad) or simulation epoch time (s)
        [[nodiscard]] T RadiusAtTrueAnomaly(T trueAnomaly) const noexcept;
        [[nodiscard]] _Vec3<T> PositionAtTrueAnomaly(T trueAnomaly) const noexcept;
        [[nodiscard]] _Vec3<T> VelocityAtTrueAnomaly(T trueAnomaly) const noexcept;
        [[nodiscard]] _StateVector<T> StateAtTrueAnomaly(T trueAnomaly) const noexcept;
        [[nodiscard]] T TrueAnomalyAtTime(T time) const noexcept;
        [[nodiscard]] _StateVector<T> EvaluateAtTime(T time) const noexcept;

        // Static factory constructors
        [[nodiscard]] static _KeplerianOrbit FromStateVector(
            const _StateVector<T>& state,
            T centralMu,
            T epoch = static_cast<T>(0)
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit FromMeanAnomalyAtEpoch(
            T semiMajorAxis,
            T eccentricity,
            T inclination,
            T longitudeOfAscendingNode,
            T argumentOfPeriapsis,
            T meanAnomalyAtEpoch,
            T epoch,
            T centralMu
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit Circular(
            T radius,
            T inclination,
            T longitudeOfAscendingNode,
            T centralMu,
            T periapsisEpoch = static_cast<T>(0)
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit FromApsides(
            T periapsisDistance,
            T apoapsisDistance,
            T inclination,
            T longitudeOfAscendingNode,
            T argumentOfPeriapsis,
            T centralMu,
            T periapsisEpoch = static_cast<T>(0)
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit Parabolic(
            T periapsisDistance,
            T inclination,
            T longitudeOfAscendingNode,
            T argumentOfPeriapsis,
            T centralMu,
            T periapsisEpoch = static_cast<T>(0)
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit Hyperbolic(
            T periapsisDistance,
            T eccentricity,
            T inclination,
            T longitudeOfAscendingNode,
            T argumentOfPeriapsis,
            T centralMu,
            T periapsisEpoch = static_cast<T>(0)
        ) noexcept;

        [[nodiscard]] static _KeplerianOrbit HyperbolicFromExcessVelocity(
            T periapsisDistance,
            T excessVelocity,
            T inclination,
            T longitudeOfAscendingNode,
            T argumentOfPeriapsis,
            T centralMu,
            T periapsisEpoch = static_cast<T>(0)
        ) noexcept;

        // Sphere-of-influence and Hill stability radii for hierarchical gravitational domains
        [[nodiscard]] static T HillSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept;
        [[nodiscard]] static T LaplaceSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept;

        [[nodiscard]] bool operator==(const _KeplerianOrbit& rhs) const noexcept;
        [[nodiscard]] bool operator!=(const _KeplerianOrbit& rhs) const noexcept { return !(*this == rhs); }
    };

    template <std::floating_point T>
    std::ostream& operator<<(std::ostream& os, const _KeplerianOrbit<T>& orbit)
    {
        return os << "KeplerianOrbit[a: " << orbit.semiMajorAxis
                  << ", e: " << orbit.eccentricity
                  << ", i: " << orbit.inclination
                  << ", Omega: " << orbit.longitudeOfAscendingNode
                  << ", omega: " << orbit.argumentOfPeriapsis
                  << ", t_p: " << orbit.periapsisEpoch << "]";
    }

    using KeplerianOrbit  = _KeplerianOrbit<float>;
    using KeplerianOrbitD = _KeplerianOrbit<double>;
}
