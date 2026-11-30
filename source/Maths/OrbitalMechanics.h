// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "MathsCommon.h"
#include "StateVector.h"
#include "Vec3.h"

#include <span>

namespace Sandbox3D::Maths
{
    // Point-mass state descriptor for gravitational n-body integration
    template <std::floating_point T>
    struct _NBodyParticle
    {
        _StateVector<T> state{};
        T               mu{ static_cast<T>(0) }; // Gravitational parameter G * m (m^3/s^2); zero for massless test particles

        constexpr _NBodyParticle() noexcept = default;
        constexpr _NBodyParticle(const _StateVector<T>& inState, T inMu) noexcept
            : state(inState)
            , mu(inMu)
        {
        }
    };

    using NBodyParticle  = _NBodyParticle<float>;
    using NBodyParticleD = _NBodyParticle<double>;

    // Unified astrodynamics solver housing analytical two-body Keplerian solvers and numerical n-body integrators
    class OrbitalMechanics final
    {
    public:
        OrbitalMechanics() = delete;

        static constexpr uint32_t DefaultMaxIterations = 64u;

        template <std::floating_point T>
        static constexpr T DefaultSolverTolerance = static_cast<T>(8) * std::numeric_limits<T>::epsilon();

        // Analytical two-body Stumpff functions and Keplerian anomaly solvers
        template <std::floating_point T>
        [[nodiscard]] static T StumpffC(T z) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T StumpffS(T z) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T SolveKeplerUniversalAnomaly(
            T radialPosition,
            T radialVelocityOverSqrtMu,
            T reciprocalSemiMajorAxis,
            T sqrtMuDeltaTime,
            T tolerance = DefaultSolverTolerance<T>,
            uint32_t maxIterations = DefaultMaxIterations
        ) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T SolveKeplerEllipticalAnomaly(
            T meanAnomaly,
            T eccentricity,
            T tolerance = DefaultSolverTolerance<T>,
            uint32_t maxIterations = DefaultMaxIterations
        ) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T SolveKeplerHyperbolicAnomaly(
            T hyperbolicMeanAnomaly,
            T eccentricity,
            T tolerance = DefaultSolverTolerance<T>,
            uint32_t maxIterations = DefaultMaxIterations
        ) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T SolveKeplerParabolicAnomaly(T barkerTerm) noexcept;

        // Hierarchical gravitational domain radii
        template <std::floating_point T>
        [[nodiscard]] static T ComputeHillSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept;

        template <std::floating_point T>
        [[nodiscard]] static T ComputeLaplaceSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept;

        // Numerical gravitational n-body solver entry points (implementations deferred to Phase 5)
        template <std::floating_point T>
        static void ComputeNBodyAccelerations(
            std::span<const _NBodyParticle<T>> particles,
            std::span<_Vec3<T>> outAccelerations,
            T softeningLengthSquared = static_cast<T>(0)
        ) noexcept;

        template <std::floating_point T>
        static void StepNBodyVelocityVerlet(
            std::span<_NBodyParticle<T>> particles,
            T deltaTime,
            T softeningLengthSquared = static_cast<T>(0)
        ) noexcept;

        template <std::floating_point T>
        static void StepNBodyYoshida4(
            std::span<_NBodyParticle<T>> particles,
            T deltaTime,
            T softeningLengthSquared = static_cast<T>(0)
        ) noexcept;

        template <std::floating_point T>
        static void StepNBodyAdaptiveRK45(
            std::span<_NBodyParticle<T>> particles,
            T deltaTime,
            T tolerance = DefaultSolverTolerance<T>,
            T softeningLengthSquared = static_cast<T>(0)
        ) noexcept;
    };
}
