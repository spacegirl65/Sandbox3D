// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "OrbitalMechanics.h"

#include <algorithm>

namespace Sandbox3D::Maths
{
    namespace
    {
        template <std::floating_point T>
        inline constexpr T StumpffSeriesThreshold = static_cast<T>(1e-4);

        template <>
        inline constexpr float StumpffSeriesThreshold<float> = 1e-2f;

        template <std::floating_point T>
        [[nodiscard]] T WrapRadiansSigned(T radians) noexcept
        {
            const T wrapped = std::fmod(radians, TwoPi<T>);
            if (wrapped > Pi<T>)
            {
                return wrapped - TwoPi<T>;
            }
            if (wrapped < -Pi<T>)
            {
                return wrapped + TwoPi<T>;
            }
            return wrapped;
        }
    }

    template <std::floating_point T>
    T OrbitalMechanics::StumpffC(T z) noexcept
    {
        if (z > StumpffSeriesThreshold<T>)
        {
            // Half-angle form 2 * sin^2(sqrt(z) / 2) / z avoids catastrophic cancellation near multiples of 2*pi
            constexpr T half = static_cast<T>(0.5);
            constexpr T two  = static_cast<T>(2);
            const T sinHalfRootZ = std::sin(half * std::sqrt(z));
            return (two * sinHalfRootZ * sinHalfRootZ) / z;
        }

        if (z < -StumpffSeriesThreshold<T>)
        {
            const T rootNegZ = std::sqrt(-z);
            return (std::cosh(rootNegZ) - static_cast<T>(1)) / (-z);
        }

        // Horner evaluation of the alternating Maclaurin series 1/2! - z/4! + z^2/6! - z^3/8! + z^4/10! - z^5/12!
        constexpr T c0 = static_cast<T>(1.0 / 2.0);
        constexpr T c1 = static_cast<T>(-1.0 / 24.0);
        constexpr T c2 = static_cast<T>(1.0 / 720.0);
        constexpr T c3 = static_cast<T>(-1.0 / 40320.0);
        constexpr T c4 = static_cast<T>(1.0 / 3628800.0);
        constexpr T c5 = static_cast<T>(-1.0 / 479001600.0);

        return c0 + z * (c1 + z * (c2 + z * (c3 + z * (c4 + z * c5))));
    }

    template <std::floating_point T>
    T OrbitalMechanics::StumpffS(T z) noexcept
    {
        if (z > StumpffSeriesThreshold<T>)
        {
            const T rootZ = std::sqrt(z);
            const T denom = rootZ * rootZ * rootZ;
            return (rootZ - std::sin(rootZ)) / denom;
        }

        if (z < -StumpffSeriesThreshold<T>)
        {
            const T rootNegZ = std::sqrt(-z);
            const T denom = rootNegZ * rootNegZ * rootNegZ;
            return (std::sinh(rootNegZ) - rootNegZ) / denom;
        }

        // Horner evaluation of the alternating Maclaurin series 1/3! - z/5! + z^2/7! - z^3/9! + z^4/11! - z^5/13!
        constexpr T s0 = static_cast<T>(1.0 / 6.0);
        constexpr T s1 = static_cast<T>(-1.0 / 120.0);
        constexpr T s2 = static_cast<T>(1.0 / 5040.0);
        constexpr T s3 = static_cast<T>(-1.0 / 362880.0);
        constexpr T s4 = static_cast<T>(1.0 / 39916800.0);
        constexpr T s5 = static_cast<T>(-1.0 / 6227020800.0);

        return s0 + z * (s1 + z * (s2 + z * (s3 + z * (s4 + z * s5))));
    }

    template <std::floating_point T>
    T OrbitalMechanics::SolveKeplerUniversalAnomaly(
        T radialPosition,
        T radialVelocityOverSqrtMu,
        T reciprocalSemiMajorAxis,
        T sqrtMuDeltaTime,
        T tolerance,
        uint32_t maxIterations
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);
        constexpr T two  = static_cast<T>(2);

        if (std::abs(sqrtMuDeltaTime) <= DefaultEpsilon<T> || radialPosition <= DefaultEpsilon<T>)
        {
            return zero;
        }

        // Dimensionless orbital energy indicator alpha * r0 = r0 / a (> 0 bound, == 0 parabolic, < 0 hyperbolic)
        const T alphaTimesR0    = reciprocalSemiMajorAxis * radialPosition;
        const T oneMinusAlphaR0 = one - alphaTimesR0;

        // Construct scale-invariant initial estimate tailored to elliptical, parabolic, or hyperbolic regime
        T chi = zero;
        if (alphaTimesR0 > DefaultEpsilon<T>)
        {
            // Bound orbit: Chobotov / Curtis linear universal estimate
            chi = sqrtMuDeltaTime * reciprocalSemiMajorAxis;
        }
        else if (alphaTimesR0 < -DefaultEpsilon<T>)
        {
            // Hyperbolic trajectory: logarithmic asymptotic initial estimate preventing sinh overflow
            const T semiMajorAxis = one / reciprocalSemiMajorAxis;
            const T signDt = (sqrtMuDeltaTime >= zero) ? one : -one;
            const T numerator = -two * reciprocalSemiMajorAxis * sqrtMuDeltaTime;
            const T denominator = radialVelocityOverSqrtMu
                + signDt * std::sqrt(-semiMajorAxis) * oneMinusAlphaR0;
            const T denomScale = std::max(one, std::sqrt(std::abs(semiMajorAxis)));
            const T safeDenom = (std::abs(denominator) <= DefaultEpsilon<T> * denomScale)
                ? (signDt * DefaultEpsilon<T> * denomScale)
                : denominator;
            const T logArg = one + numerator / safeDenom;
            chi = signDt * std::sqrt(-semiMajorAxis) * std::log(std::max(logArg, DefaultEpsilon<T>));
        }
        else
        {
            // Near-parabolic regime: rational initial estimate from radial distance
            chi = sqrtMuDeltaTime / radialPosition;
        }

        // Laguerre-Conway root finding with guaranteed global convergence across all eccentricities
        constexpr T laguerreOrder         = static_cast<T>(5);
        constexpr T laguerreOrderMinusOne = laguerreOrder - one;
        constexpr T fourOrderMinusOneSq   = static_cast<T>(4) * laguerreOrderMinusOne * laguerreOrderMinusOne;

        for (uint32_t iteration = 0; iteration < maxIterations; ++iteration)
        {
            const T chiSq = chi * chi;
            const T chiCu = chiSq * chi;
            const T z     = reciprocalSemiMajorAxis * chiSq;
            const T cVal  = StumpffC(z);
            const T sVal  = StumpffS(z);

            const T fVal = radialVelocityOverSqrtMu * chiSq * cVal
                         + oneMinusAlphaR0 * chiCu * sVal
                         + radialPosition * chi
                         - sqrtMuDeltaTime;

            const T fPrime = radialVelocityOverSqrtMu * chi * (one - z * sVal)
                           + oneMinusAlphaR0 * chiSq * cVal
                           + radialPosition;

            if (std::abs(fPrime) <= DefaultEpsilon<T>)
            {
                break;
            }

            const T fDoublePrime = radialVelocityOverSqrtMu * (one - z * cVal)
                                 + oneMinusAlphaR0 * chi * (one - z * sVal);

            const T discriminant = std::abs(fourOrderMinusOneSq * fPrime * fPrime
                - static_cast<T>(20) * laguerreOrderMinusOne * fVal * fDoublePrime);
            const T rootDiscriminant = std::sqrt(discriminant);
            const T denomPlus  = fPrime + rootDiscriminant;
            const T denomMinus = fPrime - rootDiscriminant;
            const T chosenDenom = (std::abs(denomPlus) >= std::abs(denomMinus)) ? denomPlus : denomMinus;

            if (std::abs(chosenDenom) <= DefaultEpsilon<T>)
            {
                break;
            }

            const T deltaChi = (laguerreOrder * fVal) / chosenDenom;
            chi -= deltaChi;

            if (std::abs(deltaChi) <= tolerance * std::max(one, std::abs(chi)))
            {
                break;
            }
        }

        return chi;
    }

    template <std::floating_point T>
    T OrbitalMechanics::SolveKeplerEllipticalAnomaly(
        T meanAnomaly,
        T eccentricity,
        T tolerance,
        uint32_t maxIterations
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);
        constexpr T half = static_cast<T>(0.5);
        constexpr T highEccentricityThreshold = static_cast<T>(0.8);

        const T wrappedM = WrapRadiansSigned(meanAnomaly);
        if (eccentricity <= DefaultEpsilon<T>)
        {
            return wrappedM;
        }

        T eccentricAnomaly = (eccentricity < highEccentricityThreshold)
            ? (wrappedM + eccentricity * std::sin(wrappedM))
            : ((wrappedM >= zero) ? Pi<T> : -Pi<T>);

        // Halley's third-order iteration for rapid cubic convergence even near e -> 1
        for (uint32_t iteration = 0; iteration < maxIterations; ++iteration)
        {
            const T sinE = std::sin(eccentricAnomaly);
            const T cosE = std::cos(eccentricAnomaly);
            const T fVal = eccentricAnomaly - eccentricity * sinE - wrappedM;
            const T fPrime = one - eccentricity * cosE;
            const T fDoublePrime = eccentricity * sinE;

            const T halleyDenom = fPrime - half * fVal * (fDoublePrime / std::max(fPrime, DefaultEpsilon<T>));
            if (std::abs(halleyDenom) <= DefaultEpsilon<T>)
            {
                break;
            }

            const T deltaE = fVal / halleyDenom;
            eccentricAnomaly -= deltaE;

            if (std::abs(deltaE) <= tolerance)
            {
                break;
            }
        }

        return eccentricAnomaly;
    }

    template <std::floating_point T>
    T OrbitalMechanics::SolveKeplerHyperbolicAnomaly(
        T hyperbolicMeanAnomaly,
        T eccentricity,
        T tolerance,
        uint32_t maxIterations
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);
        constexpr T two  = static_cast<T>(2);
        constexpr T half = static_cast<T>(0.5);

        if (std::abs(hyperbolicMeanAnomaly) <= DefaultEpsilon<T>)
        {
            return zero;
        }

        const T signM = (hyperbolicMeanAnomaly >= zero) ? one : -one;
        const T absM  = std::abs(hyperbolicMeanAnomaly);

        // Logarithmic initial estimate avoiding exponential blow-up for large hyperbolic mean anomalies
        T hyperbolicAnomaly = signM * std::log(two * absM / eccentricity + static_cast<T>(1.8));

        for (uint32_t iteration = 0; iteration < maxIterations; ++iteration)
        {
            const T sinhH = std::sinh(hyperbolicAnomaly);
            const T coshH = std::cosh(hyperbolicAnomaly);
            const T fVal  = eccentricity * sinhH - hyperbolicAnomaly - hyperbolicMeanAnomaly;
            const T fPrime = eccentricity * coshH - one;
            const T fDoublePrime = eccentricity * sinhH;

            const T halleyDenom = fPrime - half * fVal * (fDoublePrime / std::max(fPrime, DefaultEpsilon<T>));
            if (std::abs(halleyDenom) <= DefaultEpsilon<T>)
            {
                break;
            }

            const T deltaH = fVal / halleyDenom;
            hyperbolicAnomaly -= deltaH;

            if (std::abs(deltaH) <= tolerance)
            {
                break;
            }
        }

        return hyperbolicAnomaly;
    }

    template <std::floating_point T>
    T OrbitalMechanics::SolveKeplerParabolicAnomaly(T barkerTerm) noexcept
    {
        // Solves D^3 + 3 * D - 3 * barkerTerm = 0 via Cardano's real-root formula
        constexpr T onePointFive = static_cast<T>(1.5);
        constexpr T one          = static_cast<T>(1);

        const T halfQ = onePointFive * barkerTerm;
        const T rootTerm = std::sqrt(one + halfQ * halfQ);
        const T cubeArg = halfQ + rootTerm;
        const T u = std::cbrt(cubeArg);

        if (std::abs(u) <= DefaultEpsilon<T>)
        {
            return static_cast<T>(0);
        }

        return u - (one / u);
    }

    template <std::floating_point T>
    T OrbitalMechanics::ComputeHillSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept
    {
        constexpr T zero  = static_cast<T>(0);
        constexpr T three = static_cast<T>(3);

        if (semiMajorAxis <= zero || bodyMu <= zero || parentMu <= zero)
        {
            return zero;
        }
        return semiMajorAxis * std::cbrt(bodyMu / (three * parentMu));
    }

    template <std::floating_point T>
    T OrbitalMechanics::ComputeLaplaceSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept
    {
        constexpr T zero      = static_cast<T>(0);
        constexpr T twoFifths = static_cast<T>(0.4);

        if (semiMajorAxis <= zero || bodyMu <= zero || parentMu <= zero)
        {
            return zero;
        }
        return semiMajorAxis * std::pow(bodyMu / parentMu, twoFifths);
    }

    // Numerical n-body solver stubs; symplectic and adaptive RK45 implementations are deferred to Phase 5
    template <std::floating_point T>
    void OrbitalMechanics::ComputeNBodyAccelerations(
        [[maybe_unused]] std::span<const _NBodyParticle<T>> particles,
        [[maybe_unused]] std::span<_Vec3<T>> outAccelerations,
        [[maybe_unused]] T softeningLengthSquared
    ) noexcept
    {
    }

    template <std::floating_point T>
    void OrbitalMechanics::StepNBodyVelocityVerlet(
        [[maybe_unused]] std::span<_NBodyParticle<T>> particles,
        [[maybe_unused]] T deltaTime,
        [[maybe_unused]] T softeningLengthSquared
    ) noexcept
    {
    }

    template <std::floating_point T>
    void OrbitalMechanics::StepNBodyYoshida4(
        [[maybe_unused]] std::span<_NBodyParticle<T>> particles,
        [[maybe_unused]] T deltaTime,
        [[maybe_unused]] T softeningLengthSquared
    ) noexcept
    {
    }

    template <std::floating_point T>
    void OrbitalMechanics::StepNBodyAdaptiveRK45(
        [[maybe_unused]] std::span<_NBodyParticle<T>> particles,
        [[maybe_unused]] T deltaTime,
        [[maybe_unused]] T tolerance,
        [[maybe_unused]] T softeningLengthSquared
    ) noexcept
    {
    }

    // Explicit template instantiations
    template float OrbitalMechanics::StumpffC<float>(float) noexcept;
    template double OrbitalMechanics::StumpffC<double>(double) noexcept;
    template float OrbitalMechanics::StumpffS<float>(float) noexcept;
    template double OrbitalMechanics::StumpffS<double>(double) noexcept;
    template float OrbitalMechanics::SolveKeplerUniversalAnomaly<float>(float, float, float, float, float, uint32_t) noexcept;
    template double OrbitalMechanics::SolveKeplerUniversalAnomaly<double>(double, double, double, double, double, uint32_t) noexcept;
    template float OrbitalMechanics::SolveKeplerEllipticalAnomaly<float>(float, float, float, uint32_t) noexcept;
    template double OrbitalMechanics::SolveKeplerEllipticalAnomaly<double>(double, double, double, uint32_t) noexcept;
    template float OrbitalMechanics::SolveKeplerHyperbolicAnomaly<float>(float, float, float, uint32_t) noexcept;
    template double OrbitalMechanics::SolveKeplerHyperbolicAnomaly<double>(double, double, double, uint32_t) noexcept;
    template float OrbitalMechanics::SolveKeplerParabolicAnomaly<float>(float) noexcept;
    template double OrbitalMechanics::SolveKeplerParabolicAnomaly<double>(double) noexcept;
    template float OrbitalMechanics::ComputeHillSphereRadius<float>(float, float, float) noexcept;
    template double OrbitalMechanics::ComputeHillSphereRadius<double>(double, double, double) noexcept;
    template float OrbitalMechanics::ComputeLaplaceSphereRadius<float>(float, float, float) noexcept;
    template double OrbitalMechanics::ComputeLaplaceSphereRadius<double>(double, double, double) noexcept;
    template void OrbitalMechanics::ComputeNBodyAccelerations<float>(std::span<const _NBodyParticle<float>>, std::span<_Vec3<float>>, float) noexcept;
    template void OrbitalMechanics::ComputeNBodyAccelerations<double>(std::span<const _NBodyParticle<double>>, std::span<_Vec3<double>>, double) noexcept;
    template void OrbitalMechanics::StepNBodyVelocityVerlet<float>(std::span<_NBodyParticle<float>>, float, float) noexcept;
    template void OrbitalMechanics::StepNBodyVelocityVerlet<double>(std::span<_NBodyParticle<double>>, double, double) noexcept;
    template void OrbitalMechanics::StepNBodyYoshida4<float>(std::span<_NBodyParticle<float>>, float, float) noexcept;
    template void OrbitalMechanics::StepNBodyYoshida4<double>(std::span<_NBodyParticle<double>>, double, double) noexcept;
    template void OrbitalMechanics::StepNBodyAdaptiveRK45<float>(std::span<_NBodyParticle<float>>, float, float, float) noexcept;
    template void OrbitalMechanics::StepNBodyAdaptiveRK45<double>(std::span<_NBodyParticle<double>>, double, double, double) noexcept;
}
