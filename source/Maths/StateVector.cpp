// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "StateVector.h"
#include "OrbitalMechanics.h"

#include <algorithm>

namespace Sandbox3D::Maths
{
    template <std::floating_point T>
    T _StateVector<T>::Radius() const noexcept
    {
        return position.Length();
    }

    template <std::floating_point T>
    T _StateVector<T>::RadialVelocity() const noexcept
    {
        const T r = Radius();
        if (r <= DefaultEpsilon<T>)
        {
            return static_cast<T>(0);
        }
        return position.Dot(velocity) / r;
    }

    template <std::floating_point T>
    T _StateVector<T>::SpecificEnergy(T centralMu) const noexcept
    {
        constexpr T half = static_cast<T>(0.5);
        const T r = Radius();
        if (r <= DefaultEpsilon<T>)
        {
            return static_cast<T>(0);
        }
        return half * velocity.LengthSquared() - (centralMu / r);
    }

    template <std::floating_point T>
    _Vec3<T> _StateVector<T>::SpecificAngularMomentum() const noexcept
    {
        // Left-handed specific orbital angular momentum h = v x r (points along +Y Up for prograde XZ ecliptic motion)
        return velocity.Cross(position);
    }

    template <std::floating_point T>
    _Vec3<T> _StateVector<T>::EccentricityVector(T centralMu) const noexcept
    {
        const T r = Radius();
        if (r <= DefaultEpsilon<T> || centralMu <= DefaultEpsilon<T>)
        {
            return _Vec3<T>::Zero();
        }

        // Coordinate-handedness-independent Laplace-Runge-Lenz eccentricity vector pointing towards periapsis
        const T invMu = static_cast<T>(1) / centralMu;
        const T rScale = velocity.LengthSquared() - (centralMu / r);
        const T vScale = position.Dot(velocity);
        return (position * rScale - velocity * vScale) * invMu;
    }

    template <std::floating_point T>
    T _StateVector<T>::ReciprocalSemiMajorAxis(T centralMu) const noexcept
    {
        constexpr T two = static_cast<T>(2);
        const T r = Radius();
        if (r <= DefaultEpsilon<T> || centralMu <= DefaultEpsilon<T>)
        {
            return static_cast<T>(0);
        }
        return (two / r) - (velocity.LengthSquared() / centralMu);
    }

    template <std::floating_point T>
    _Vec3<T> _StateVector<T>::CircularVelocity(T centralMu) const noexcept
    {
        const T r = Radius();
        if (r <= DefaultEpsilon<T> || centralMu <= static_cast<T>(0))
        {
            return _Vec3<T>::Zero();
        }

        // Prograde tangential direction in the instantaneous orbital plane (falls back to ecliptic prograde when h = 0)
        _Vec3<T> tangent = position.Cross(SpecificAngularMomentum());
        if (tangent.LengthSquared() <= DefaultEpsilon<T> * r * r)
        {
            tangent = position.Cross(_Vec3<T>::UnitY());
            if (tangent.LengthSquared() <= DefaultEpsilon<T> * r * r)
            {
                tangent = _Vec3<T>::UnitX();
            }
        }

        return tangent.Normalised() * std::sqrt(centralMu / r);
    }

    template <std::floating_point T>
    _Vec3<T> _StateVector<T>::EscapeVelocity(T centralMu) const noexcept
    {
        constexpr T two = static_cast<T>(2);
        const T r = Radius();
        if (r <= DefaultEpsilon<T> || centralMu <= static_cast<T>(0))
        {
            return _Vec3<T>::Zero();
        }

        const T escapeMagnitude = std::sqrt((two * centralMu) / r);
        if (velocity.LengthSquared() > DefaultEpsilon<T>)
        {
            return velocity.Normalised() * escapeMagnitude;
        }

        const _Vec3<T> progradeTangent = CircularVelocity(centralMu);
        if (progradeTangent.LengthSquared() > DefaultEpsilon<T>)
        {
            return progradeTangent.Normalised() * escapeMagnitude;
        }

        return _Vec3<T>::Zero();
    }

    template <std::floating_point T>
    _StateVector<T> _StateVector<T>::PropagateKeplerian(T centralMu, T deltaTime) const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        if (std::abs(deltaTime) <= DefaultEpsilon<T>)
        {
            return *this;
        }

        const T r0 = Radius();
        if (r0 <= DefaultEpsilon<T> || centralMu <= DefaultEpsilon<T>)
        {
            return _StateVector<T>(position + velocity * deltaTime, velocity);
        }

        const T sqrtMu = std::sqrt(centralMu);
        const T alpha  = ReciprocalSemiMajorAxis(centralMu);
        const T alphaTimesR0 = alpha * r0;

        // Symmetrically reduce bound propagation intervals into [-period / 2, +period / 2] to keep |sqrt(z)| <= pi over arbitrarily long epochs
        T effectiveDeltaTime = deltaTime;
        if (alphaTimesR0 > DefaultEpsilon<T>)
        {
            constexpr T half = static_cast<T>(0.5);
            const T alphaRoot = std::sqrt(alpha);
            const T period = TwoPi<T> / (sqrtMu * alpha * alphaRoot);
            if (std::abs(effectiveDeltaTime) > half * period)
            {
                effectiveDeltaTime = std::remainder(effectiveDeltaTime, period);
            }
        }

        if (std::abs(effectiveDeltaTime) <= DefaultEpsilon<T>)
        {
            return *this;
        }

        const T radialVelOverSqrtMu = position.Dot(velocity) / sqrtMu;
        const T sqrtMuDt = sqrtMu * effectiveDeltaTime;

        const T chi   = OrbitalMechanics::SolveKeplerUniversalAnomaly(r0, radialVelOverSqrtMu, alpha, sqrtMuDt);
        const T chiSq = chi * chi;
        const T chiCu = chiSq * chi;
        const T z     = alpha * chiSq;
        const T cVal  = OrbitalMechanics::StumpffC(z);
        const T sVal  = OrbitalMechanics::StumpffS(z);

        // Evaluate Lagrange f and g position coefficients
        const T f = one - (chiSq / r0) * cVal;
        const T g = effectiveDeltaTime - (chiCu / sqrtMu) * sVal;

        const _Vec3<T> newPosition = position * f + velocity * g;
        const T rNew = newPosition.Length();
        if (rNew <= DefaultEpsilon<T>)
        {
            return _StateVector<T>(newPosition, zero * velocity);
        }

        // Evaluate Lagrange fDot and gDot velocity coefficients
        const T fDot = (sqrtMu / (rNew * r0)) * (z * chi * sVal - chi);
        const T gDot = one - (chiSq / rNew) * cVal;
        const _Vec3<T> newVelocity = position * fDot + velocity * gDot;

        return _StateVector<T>(newPosition, newVelocity);
    }

    template <std::floating_point T>
    bool _StateVector<T>::operator==(const _StateVector& rhs) const noexcept
    {
        return position == rhs.position && velocity == rhs.velocity;
    }

    // Explicit template instantiations
    template struct _StateVector<float>;
    template struct _StateVector<double>;
}
