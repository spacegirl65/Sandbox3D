// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "KeplerianOrbit.h"
#include "OrbitalMechanics.h"

#include <algorithm>

namespace Sandbox3D::Maths
{
    namespace
    {
        template <std::floating_point T>
        inline constexpr T ConicEccentricityTolerance = static_cast<T>(1e-8);

        template <>
        inline constexpr float ConicEccentricityTolerance<float> = 1e-4f;

        template <std::floating_point T>
        [[nodiscard]] T WrapRadiansPositive(T radians) noexcept
        {
            const T wrapped = std::fmod(radians, TwoPi<T>);
            return (wrapped < static_cast<T>(0)) ? (wrapped + TwoPi<T>) : wrapped;
        }
    }

    template <std::floating_point T>
    ConicType _KeplerianOrbit<T>::GetConicType() const noexcept
    {
        constexpr T one = static_cast<T>(1);
        if (eccentricity <= ConicEccentricityTolerance<T>)
        {
            return ConicType::Circular;
        }
        if (std::abs(eccentricity - one) <= ConicEccentricityTolerance<T> || !std::isfinite(semiMajorAxis))
        {
            return ConicType::Parabolic;
        }
        return (eccentricity < one) ? ConicType::Elliptical : ConicType::Hyperbolic;
    }

    template <std::floating_point T>
    bool _KeplerianOrbit<T>::IsBound() const noexcept
    {
        const ConicType type = GetConicType();
        return type == ConicType::Circular || type == ConicType::Elliptical;
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::GetSemiLatusRectum() const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        if (IsParabolic())
        {
            return (semiLatusRectumOverride > zero) ? semiLatusRectumOverride : zero;
        }
        return semiMajorAxis * (one - eccentricity * eccentricity);
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::GetPeriapsisDistance() const noexcept
    {
        constexpr T one = static_cast<T>(1);
        return GetSemiLatusRectum() / (one + eccentricity);
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::GetApoapsisDistance() const noexcept
    {
        constexpr T one = static_cast<T>(1);
        if (!IsBound())
        {
            return std::numeric_limits<T>::infinity();
        }
        return semiMajorAxis * (one + eccentricity);
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::GetMeanMotion() const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        if (centralMu <= zero)
        {
            return zero;
        }

        if (IsParabolic())
        {
            const T p = GetSemiLatusRectum();
            if (p <= DefaultEpsilon<T>)
            {
                return zero;
            }
            return std::sqrt(centralMu / (p * p * p));
        }

        const T absA = std::abs(semiMajorAxis);
        if (absA <= DefaultEpsilon<T>)
        {
            return zero;
        }
        return std::sqrt(centralMu / (absA * absA * absA));
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::GetOrbitalPeriod() const noexcept
    {
        if (!IsBound())
        {
            return std::numeric_limits<T>::infinity();
        }

        const T meanMotion = GetMeanMotion();
        if (meanMotion <= DefaultEpsilon<T>)
        {
            return std::numeric_limits<T>::infinity();
        }
        return TwoPi<T> / meanMotion;
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::GetHyperbolicExcessVelocity() const noexcept
    {
        constexpr T one = static_cast<T>(1);
        if (!IsHyperbolic() || eccentricity <= one + ConicEccentricityTolerance<T> || centralMu <= static_cast<T>(0))
        {
            return _Vec3<T>::Zero();
        }
        const T asymptoteTrueAnomaly = std::acos(-one / eccentricity);
        return VelocityAtTrueAnomaly(asymptoteTrueAnomaly);
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::GetPeriapsisDirection() const noexcept
    {
        const T cosOmega = std::cos(longitudeOfAscendingNode);
        const T sinOmega = std::sin(longitudeOfAscendingNode);
        const T cosArg   = std::cos(argumentOfPeriapsis);
        const T sinArg   = std::sin(argumentOfPeriapsis);
        const T cosInc   = std::cos(inclination);
        const T sinInc   = std::sin(inclination);

        return _Vec3<T>(
            cosOmega * cosArg - sinOmega * sinArg * cosInc,
            sinArg * sinInc,
            sinOmega * cosArg + cosOmega * sinArg * cosInc
        );
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::GetSemiLatusDirection() const noexcept
    {
        const T cosOmega = std::cos(longitudeOfAscendingNode);
        const T sinOmega = std::sin(longitudeOfAscendingNode);
        const T cosArg   = std::cos(argumentOfPeriapsis);
        const T sinArg   = std::sin(argumentOfPeriapsis);
        const T cosInc   = std::cos(inclination);
        const T sinInc   = std::sin(inclination);

        return _Vec3<T>(
            -cosOmega * sinArg - sinOmega * cosArg * cosInc,
            cosArg * sinInc,
            -sinOmega * sinArg + cosOmega * cosArg * cosInc
        );
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::GetOrbitNormal() const noexcept
    {
        const T cosOmega = std::cos(longitudeOfAscendingNode);
        const T sinOmega = std::sin(longitudeOfAscendingNode);
        const T cosInc   = std::cos(inclination);
        const T sinInc   = std::sin(inclination);

        return _Vec3<T>(
            sinOmega * sinInc,
            cosInc,
            -cosOmega * sinInc
        );
    }

    template <std::floating_point T>
    _Mat3x3<T> _KeplerianOrbit<T>::GetPerifocalToInertialMatrix() const noexcept
    {
        // Row 0 maps local +X to periapsis pHat, Row 1 maps local +Y to orbital normal wHat, Row 2 maps local +Z to qHat (det == +1)
        const _Vec3<T> pHat = GetPeriapsisDirection();
        const _Vec3<T> wHat = GetOrbitNormal();
        const _Vec3<T> qHat = GetSemiLatusDirection();

        return _Mat3x3<T>(
            pHat.x, pHat.y, pHat.z,
            wHat.x, wHat.y, wHat.z,
            qHat.x, qHat.y, qHat.z
        );
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::RadiusAtTrueAnomaly(T trueAnomaly) const noexcept
    {
        constexpr T one = static_cast<T>(1);
        const T denom = one + eccentricity * std::cos(trueAnomaly);
        if (std::abs(denom) <= DefaultEpsilon<T>)
        {
            return std::numeric_limits<T>::infinity();
        }
        return GetSemiLatusRectum() / denom;
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::PositionAtTrueAnomaly(T trueAnomaly) const noexcept
    {
        const T r = RadiusAtTrueAnomaly(trueAnomaly);
        if (!std::isfinite(r))
        {
            return _Vec3<T>::Zero();
        }
        return GetPeriapsisDirection() * (r * std::cos(trueAnomaly))
             + GetSemiLatusDirection() * (r * std::sin(trueAnomaly));
    }

    template <std::floating_point T>
    _Vec3<T> _KeplerianOrbit<T>::VelocityAtTrueAnomaly(T trueAnomaly) const noexcept
    {
        const T p = GetSemiLatusRectum();
        if (p <= DefaultEpsilon<T> || centralMu <= static_cast<T>(0))
        {
            return _Vec3<T>::Zero();
        }

        const T velocityScale = std::sqrt(centralMu / p);
        const T pComp = -std::sin(trueAnomaly) * velocityScale;
        const T qComp = (eccentricity + std::cos(trueAnomaly)) * velocityScale;
        return GetPeriapsisDirection() * pComp + GetSemiLatusDirection() * qComp;
    }

    template <std::floating_point T>
    _StateVector<T> _KeplerianOrbit<T>::StateAtTrueAnomaly(T trueAnomaly) const noexcept
    {
        const _Vec3<T> pHat = GetPeriapsisDirection();
        const _Vec3<T> qHat = GetSemiLatusDirection();
        const T p = GetSemiLatusRectum();

        if (p <= DefaultEpsilon<T> || centralMu <= static_cast<T>(0))
        {
            return _StateVector<T>::Zero();
        }

        const T cosNu = std::cos(trueAnomaly);
        const T sinNu = std::sin(trueAnomaly);
        const T denom = static_cast<T>(1) + eccentricity * cosNu;
        if (std::abs(denom) <= DefaultEpsilon<T>)
        {
            return _StateVector<T>::Zero();
        }

        const T r = p / denom;
        const T velocityScale = std::sqrt(centralMu / p);

        const _Vec3<T> pos = pHat * (r * cosNu) + qHat * (r * sinNu);
        const _Vec3<T> vel = pHat * (-sinNu * velocityScale) + qHat * ((eccentricity + cosNu) * velocityScale);
        return _StateVector<T>(pos, vel);
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::TrueAnomalyAtTime(T time) const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);
        constexpr T two  = static_cast<T>(2);
        constexpr T half = static_cast<T>(0.5);

        const T deltaTime = time - periapsisEpoch;
        const ConicType type = GetConicType();
        const T meanMotion = GetMeanMotion();

        if (meanMotion <= zero || !std::isfinite(meanMotion))
        {
            return zero;
        }

        if (type == ConicType::Circular)
        {
            return WrapRadiansPositive(meanMotion * deltaTime);
        }

        if (type == ConicType::Elliptical)
        {
            const T meanAnomaly = meanMotion * deltaTime;
            const T eccentricAnomaly = OrbitalMechanics::SolveKeplerEllipticalAnomaly(meanAnomaly, eccentricity);
            const T halfE = half * eccentricAnomaly;
            return two * std::atan2(
                std::sqrt(one + eccentricity) * std::sin(halfE),
                std::sqrt(one - eccentricity) * std::cos(halfE)
            );
        }

        if (type == ConicType::Parabolic)
        {
            const T barkerTerm = two * meanMotion * deltaTime;
            const T d = OrbitalMechanics::SolveKeplerParabolicAnomaly(barkerTerm);
            return two * std::atan(d);
        }

        // Hyperbolic trajectory (e > 1)
        const T hyperbolicMeanAnomaly = meanMotion * deltaTime;
        const T hyperbolicAnomaly = OrbitalMechanics::SolveKeplerHyperbolicAnomaly(hyperbolicMeanAnomaly, eccentricity);
        const T halfH = half * hyperbolicAnomaly;
        return two * std::atan2(
            std::sqrt(eccentricity + one) * std::sinh(halfH),
            std::sqrt(eccentricity - one) * std::cosh(halfH)
        );
    }

    template <std::floating_point T>
    _StateVector<T> _KeplerianOrbit<T>::EvaluateAtTime(T time) const noexcept
    {
        // Construct exact periapsis phase-space state and propagate via singularity-free Universal Variable solver
        const _StateVector<T> periapsisState = StateAtTrueAnomaly(static_cast<T>(0));
        return periapsisState.PropagateKeplerian(centralMu, time - periapsisEpoch);
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::FromStateVector(
        const _StateVector<T>& state,
        T centralMu,
        T epoch
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);
        constexpr T two  = static_cast<T>(2);
        constexpr T half = static_cast<T>(0.5);

        _KeplerianOrbit<T> orbit{};
        orbit.centralMu = centralMu;
        orbit.periapsisEpoch = epoch;

        const T r = state.Radius();
        if (r <= DefaultEpsilon<T> || centralMu <= DefaultEpsilon<T>)
        {
            return orbit;
        }

        const _Vec3<T> hVec = state.SpecificAngularMomentum();
        const T hMag = hVec.Length();
        if (hMag <= DefaultEpsilon<T>)
        {
            // Degenerate rectilinear trajectory
            return orbit;
        }

        const _Vec3<T> wHat = hVec / hMag;
        orbit.inclination = std::acos(Clamp(wHat.y, -one, one));

        // Ascending node vector in XZ ecliptic reference plane: n = h_LH x UnitY = (-h.z, 0, h.x)
        const _Vec3<T> nodeVec(-hVec.z, zero, hVec.x);
        const T nodeMag = nodeVec.Length();
        const bool isEquatorial = (nodeMag <= ConicEccentricityTolerance<T> * hMag);

        _Vec3<T> nHat = _Vec3<T>::UnitX();
        if (!isEquatorial)
        {
            nHat = nodeVec / nodeMag;
            orbit.longitudeOfAscendingNode = WrapRadiansPositive(std::atan2(nHat.z, nHat.x));
        }
        else
        {
            orbit.longitudeOfAscendingNode = zero;
        }

        // In-plane 90-degree prograde companion to ascending node direction
        const _Vec3<T> mHat = nHat.Cross(wHat);

        const _Vec3<T> eVec = state.EccentricityVector(centralMu);
        const T eMag = eVec.Length();
        orbit.eccentricity = eMag;

        const bool isCircular = (eMag <= ConicEccentricityTolerance<T>);
        _Vec3<T> pHat = nHat;
        if (!isCircular)
        {
            pHat = eVec / eMag;
            orbit.argumentOfPeriapsis = WrapRadiansPositive(std::atan2(eVec.Dot(mHat), eVec.Dot(nHat)));
        }
        else
        {
            orbit.argumentOfPeriapsis = zero;
            orbit.eccentricity = zero;
        }

        const _Vec3<T> qHat = pHat.Cross(wHat);
        const T trueAnomaly = std::atan2(state.position.Dot(qHat), state.position.Dot(pHat));

        const T alpha = state.ReciprocalSemiMajorAxis(centralMu);
        const T semiLatus = (hMag * hMag) / centralMu;

        if (std::abs(eMag - one) <= ConicEccentricityTolerance<T>)
        {
            // Parabolic trajectory: Barker's time since periapsis
            orbit.eccentricity = one;
            orbit.semiMajorAxis = std::numeric_limits<T>::infinity();
            orbit.semiLatusRectumOverride = semiLatus;

            const T d = std::tan(half * trueAnomaly);
            const T timeSincePeriapsis = half * std::sqrt((semiLatus * semiLatus * semiLatus) / centralMu)
                * (d + (d * d * d) / static_cast<T>(3));
            orbit.periapsisEpoch = epoch - timeSincePeriapsis;
        }
        else if (alpha > zero)
        {
            // Circular or elliptical bound orbit
            orbit.semiMajorAxis = isCircular ? r : (one / alpha);
            orbit.semiLatusRectumOverride = zero;

            const T meanMotion = orbit.GetMeanMotion();
            if (meanMotion > DefaultEpsilon<T>)
            {
                if (isCircular)
                {
                    const T wrappedNu = WrapRadiansPositive(trueAnomaly);
                    orbit.periapsisEpoch = epoch - (wrappedNu / meanMotion);
                }
                else
                {
                    const T halfNu = half * trueAnomaly;
                    const T eccentricAnomaly = two * std::atan2(
                        std::sqrt(one - eMag) * std::sin(halfNu),
                        std::sqrt(one + eMag) * std::cos(halfNu)
                    );
                    const T meanAnomaly = eccentricAnomaly - eMag * std::sin(eccentricAnomaly);
                    orbit.periapsisEpoch = epoch - (meanAnomaly / meanMotion);
                }
            }
        }
        else
        {
            // Hyperbolic escape trajectory (alpha < 0, e > 1)
            orbit.semiMajorAxis = one / alpha;
            orbit.semiLatusRectumOverride = zero;

            const T meanMotion = orbit.GetMeanMotion();
            if (meanMotion > DefaultEpsilon<T>)
            {
                const T halfNu = half * trueAnomaly;
                const T maxTanhArg = one - DefaultEpsilon<T>;
                const T tanhArg = Clamp(
                    std::sqrt((eMag - one) / (eMag + one)) * std::tan(halfNu),
                    -maxTanhArg,
                    maxTanhArg
                );
                const T hyperbolicAnomaly = two * std::atanh(tanhArg);
                const T hyperbolicMeanAnomaly = eMag * std::sinh(hyperbolicAnomaly) - hyperbolicAnomaly;
                orbit.periapsisEpoch = epoch - (hyperbolicMeanAnomaly / meanMotion);
            }
        }

        return orbit;
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::FromMeanAnomalyAtEpoch(
        T semiMajorAxis,
        T eccentricity,
        T inclination,
        T longitudeOfAscendingNode,
        T argumentOfPeriapsis,
        T meanAnomalyAtEpoch,
        T epoch,
        T centralMu
    ) noexcept
    {
        _KeplerianOrbit<T> orbit(
            semiMajorAxis,
            eccentricity,
            inclination,
            longitudeOfAscendingNode,
            argumentOfPeriapsis,
            epoch,
            centralMu
        );

        const T meanMotion = orbit.GetMeanMotion();
        if (meanMotion > DefaultEpsilon<T>)
        {
            orbit.periapsisEpoch = epoch - (meanAnomalyAtEpoch / meanMotion);
        }

        return orbit;
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::Circular(
        T radius,
        T inclination,
        T longitudeOfAscendingNode,
        T centralMu,
        T periapsisEpoch
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        return _KeplerianOrbit<T>(
            radius,
            zero,
            inclination,
            longitudeOfAscendingNode,
            zero,
            periapsisEpoch,
            centralMu,
            zero
        );
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::FromApsides(
        T periapsisDistance,
        T apoapsisDistance,
        T inclination,
        T longitudeOfAscendingNode,
        T argumentOfPeriapsis,
        T centralMu,
        T periapsisEpoch
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T half = static_cast<T>(0.5);

        const T sum = periapsisDistance + apoapsisDistance;
        const T semiMajor = half * sum;
        const T ecc = (sum > DefaultEpsilon<T>) ? ((apoapsisDistance - periapsisDistance) / sum) : zero;

        return _KeplerianOrbit<T>(
            semiMajor,
            std::max(zero, ecc),
            inclination,
            longitudeOfAscendingNode,
            argumentOfPeriapsis,
            periapsisEpoch,
            centralMu,
            zero
        );
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::Parabolic(
        T periapsisDistance,
        T inclination,
        T longitudeOfAscendingNode,
        T argumentOfPeriapsis,
        T centralMu,
        T periapsisEpoch
    ) noexcept
    {
        constexpr T one = static_cast<T>(1);
        constexpr T two = static_cast<T>(2);

        return _KeplerianOrbit<T>(
            std::numeric_limits<T>::infinity(),
            one,
            inclination,
            longitudeOfAscendingNode,
            argumentOfPeriapsis,
            periapsisEpoch,
            centralMu,
            two * periapsisDistance
        );
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::Hyperbolic(
        T periapsisDistance,
        T eccentricity,
        T inclination,
        T longitudeOfAscendingNode,
        T argumentOfPeriapsis,
        T centralMu,
        T periapsisEpoch
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        if (eccentricity <= one + ConicEccentricityTolerance<T>)
        {
            return Parabolic(
                periapsisDistance,
                inclination,
                longitudeOfAscendingNode,
                argumentOfPeriapsis,
                centralMu,
                periapsisEpoch
            );
        }

        const T semiMajor = -periapsisDistance / (eccentricity - one);
        return _KeplerianOrbit<T>(
            semiMajor,
            eccentricity,
            inclination,
            longitudeOfAscendingNode,
            argumentOfPeriapsis,
            periapsisEpoch,
            centralMu,
            zero
        );
    }

    template <std::floating_point T>
    _KeplerianOrbit<T> _KeplerianOrbit<T>::HyperbolicFromExcessVelocity(
        T periapsisDistance,
        T excessVelocity,
        T inclination,
        T longitudeOfAscendingNode,
        T argumentOfPeriapsis,
        T centralMu,
        T periapsisEpoch
    ) noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        const T vInfSq = excessVelocity * excessVelocity;
        if (excessVelocity <= DefaultEpsilon<T> || centralMu <= zero || vInfSq <= DefaultEpsilon<T>)
        {
            return Parabolic(
                periapsisDistance,
                inclination,
                longitudeOfAscendingNode,
                argumentOfPeriapsis,
                centralMu,
                periapsisEpoch
            );
        }

        const T semiMajor = -centralMu / vInfSq;
        const T ecc = one + (periapsisDistance * vInfSq) / centralMu;
        return _KeplerianOrbit<T>(
            semiMajor,
            ecc,
            inclination,
            longitudeOfAscendingNode,
            argumentOfPeriapsis,
            periapsisEpoch,
            centralMu,
            zero
        );
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::HillSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept
    {
        return OrbitalMechanics::ComputeHillSphereRadius(semiMajorAxis, bodyMu, parentMu);
    }

    template <std::floating_point T>
    T _KeplerianOrbit<T>::LaplaceSphereRadius(T semiMajorAxis, T bodyMu, T parentMu) noexcept
    {
        return OrbitalMechanics::ComputeLaplaceSphereRadius(semiMajorAxis, bodyMu, parentMu);
    }

    template <std::floating_point T>
    bool _KeplerianOrbit<T>::operator==(const _KeplerianOrbit& rhs) const noexcept
    {
        const bool sameAxis = (IsParabolic() && rhs.IsParabolic())
            ? ApproximatelyEqual(semiLatusRectumOverride, rhs.semiLatusRectumOverride)
            : ApproximatelyEqual(semiMajorAxis, rhs.semiMajorAxis);

        return sameAxis
            && ApproximatelyEqual(eccentricity, rhs.eccentricity)
            && ApproximatelyEqual(inclination, rhs.inclination)
            && ApproximatelyEqual(longitudeOfAscendingNode, rhs.longitudeOfAscendingNode)
            && ApproximatelyEqual(argumentOfPeriapsis, rhs.argumentOfPeriapsis)
            && ApproximatelyEqual(periapsisEpoch, rhs.periapsisEpoch)
            && ApproximatelyEqual(centralMu, rhs.centralMu);
    }

    // Explicit template instantiations
    template struct _KeplerianOrbit<float>;
    template struct _KeplerianOrbit<double>;
}
