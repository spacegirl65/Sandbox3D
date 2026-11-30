// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "MathsCommon.h"
#include "Vec3.h"

#include <iostream>

namespace Sandbox3D::Maths
{
    // Translational Cartesian phase-space state vector storing parent-relative position (m) and velocity (m/s)
    // Shared across analytical Keplerian propagation and numerical n-body integrators
    template <std::floating_point T>
    struct _StateVector
    {
        _Vec3<T> position{ static_cast<T>(0), static_cast<T>(0), static_cast<T>(0) };
        _Vec3<T> velocity{ static_cast<T>(0), static_cast<T>(0), static_cast<T>(0) };

        constexpr _StateVector() noexcept = default;
        constexpr _StateVector(const _Vec3<T>& inPosition, const _Vec3<T>& inVelocity) noexcept
            : position(inPosition)
            , velocity(inVelocity)
        {
        }

        // Multi-precision conversion constructor
        template <std::floating_point U>
        constexpr explicit _StateVector(const _StateVector<U>& other) noexcept
            : position(other.position)
            , velocity(other.velocity)
        {
        }

        // Instantaneous kinematic and dynamical invariants relative to a central gravitational parameter mu = G * M
        [[nodiscard]] constexpr const _Vec3<T>& Position() const noexcept { return position; }
        [[nodiscard]] constexpr const _Vec3<T>& Velocity() const noexcept { return velocity; }
        [[nodiscard]] T Radius() const noexcept;
        [[nodiscard]] constexpr T RadiusSquared() const noexcept { return position.LengthSquared(); }
        [[nodiscard]] T RadialVelocity() const noexcept;
        [[nodiscard]] T SpecificEnergy(T centralMu) const noexcept;
        [[nodiscard]] _Vec3<T> SpecificAngularMomentum() const noexcept;
        [[nodiscard]] _Vec3<T> EccentricityVector(T centralMu) const noexcept;
        [[nodiscard]] T ReciprocalSemiMajorAxis(T centralMu) const noexcept;
        [[nodiscard]] _Vec3<T> CircularVelocity(T centralMu) const noexcept;
        [[nodiscard]] _Vec3<T> EscapeVelocity(T centralMu) const noexcept;

        // Singularity-free two-body propagation over deltaTime (s) via Universal Variable Lagrange f and g coefficients
        [[nodiscard]] _StateVector PropagateKeplerian(T centralMu, T deltaTime) const noexcept;

        [[nodiscard]] static constexpr _StateVector Zero() noexcept { return _StateVector(); }

        [[nodiscard]] bool operator==(const _StateVector& rhs) const noexcept;
        [[nodiscard]] bool operator!=(const _StateVector& rhs) const noexcept { return !(*this == rhs); }
    };

    template <std::floating_point T>
    std::ostream& operator<<(std::ostream& os, const _StateVector<T>& state)
    {
        return os << "StateVector[pos: (" << state.position.x << ", " << state.position.y << ", " << state.position.z
                  << "), vel: (" << state.velocity.x << ", " << state.velocity.y << ", " << state.velocity.z << ")]";
    }

    using StateVector  = _StateVector<float>;
    using StateVectorD = _StateVector<double>;
}
