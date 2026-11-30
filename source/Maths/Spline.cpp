// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Spline.h"

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Maths
{
    namespace
    {
        template <std::floating_point T>
        [[nodiscard]] T WrapUnitParameter(T u) noexcept
        {
            constexpr T zero = static_cast<T>(0);
            constexpr T one  = static_cast<T>(1);
            const T wrapped = std::fmod(u, one);
            return (wrapped < zero) ? (wrapped + one) : wrapped;
        }
    }

    // --- _CubicHermiteSpline ---

    template <std::floating_point T>
    _CubicHermiteSpline<T>::_CubicHermiteSpline(std::vector<Knot> knots, bool closed) noexcept
        : m_knots(std::move(knots))
        , m_closed(closed)
    {
    }

    template <std::floating_point T>
    void _CubicHermiteSpline<T>::AddKnot(const _Vec3<T>& position, const _Vec3<T>& tangent)
    {
        m_knots.emplace_back(position, tangent);
    }

    template <std::floating_point T>
    void _CubicHermiteSpline<T>::AddKnot(const Knot& knot)
    {
        m_knots.push_back(knot);
    }

    template <std::floating_point T>
    void _CubicHermiteSpline<T>::SetKnots(std::span<const Knot> knots)
    {
        m_knots.assign(knots.begin(), knots.end());
    }

    template <std::floating_point T>
    size_t _CubicHermiteSpline<T>::GetSegmentCount() const noexcept
    {
        if (m_knots.size() < 2)
        {
            return 0;
        }
        return m_closed ? m_knots.size() : (m_knots.size() - 1);
    }

    template <std::floating_point T>
    void _CubicHermiteSpline<T>::ResolveSegment(T u, size_t& outSegmentIndex, T& outLocalT) const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        const size_t segmentCount = GetSegmentCount();
        if (segmentCount == 0)
        {
            outSegmentIndex = 0;
            outLocalT = zero;
            return;
        }

        const T normalised = m_closed ? WrapUnitParameter(u) : Clamp(u, zero, one);
        const T scaled = normalised * static_cast<T>(segmentCount);
        size_t index = static_cast<size_t>(std::floor(scaled));
        if (index >= segmentCount)
        {
            index = segmentCount - 1;
            outLocalT = one;
        }
        else
        {
            outLocalT = scaled - static_cast<T>(index);
        }

        outSegmentIndex = index;
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::Evaluate(T u) const noexcept
    {
        if (m_knots.empty())
        {
            return _Vec3<T>::Zero();
        }
        if (m_knots.size() == 1)
        {
            return m_knots[0].position;
        }

        size_t segIdx = 0;
        T localT = static_cast<T>(0);
        ResolveSegment(u, segIdx, localT);

        const Knot& k0 = m_knots[segIdx];
        const Knot& k1 = m_knots[(segIdx + 1) % m_knots.size()];
        return EvaluateSegment(k0.position, k0.tangent, k1.position, k1.tangent, localT);
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::EvaluateDerivative(T u) const noexcept
    {
        if (m_knots.size() < 2)
        {
            return _Vec3<T>::Zero();
        }

        size_t segIdx = 0;
        T localT = static_cast<T>(0);
        ResolveSegment(u, segIdx, localT);

        const Knot& k0 = m_knots[segIdx];
        const Knot& k1 = m_knots[(segIdx + 1) % m_knots.size()];
        const T scale = static_cast<T>(GetSegmentCount());
        return EvaluateSegmentDerivative(k0.position, k0.tangent, k1.position, k1.tangent, localT) * scale;
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::EvaluateSecondDerivative(T u) const noexcept
    {
        if (m_knots.size() < 2)
        {
            return _Vec3<T>::Zero();
        }

        size_t segIdx = 0;
        T localT = static_cast<T>(0);
        ResolveSegment(u, segIdx, localT);

        const Knot& k0 = m_knots[segIdx];
        const Knot& k1 = m_knots[(segIdx + 1) % m_knots.size()];
        const T scale = static_cast<T>(GetSegmentCount());
        return EvaluateSegmentSecondDerivative(k0.position, k0.tangent, k1.position, k1.tangent, localT) * (scale * scale);
    }

    template <std::floating_point T>
    std::vector<_Vec3<T>> _CubicHermiteSpline<T>::Sample(uint32_t subdivisionsPerSegment) const
    {
        std::vector<_Vec3<T>> samples;
        if (m_knots.empty())
        {
            return samples;
        }
        if (m_knots.size() == 1)
        {
            samples.push_back(m_knots[0].position);
            return samples;
        }

        const uint32_t safeSubdivisions = std::max(1u, subdivisionsPerSegment);
        const size_t segmentCount = GetSegmentCount();
        const size_t totalSteps = segmentCount * static_cast<size_t>(safeSubdivisions);
        samples.reserve(totalSteps + 1);

        const T invSteps = static_cast<T>(1) / static_cast<T>(totalSteps);
        for (size_t step = 0; step <= totalSteps; ++step)
        {
            const T u = static_cast<T>(step) * invSteps;
            samples.push_back(Evaluate(u));
        }
        return samples;
    }

    template <std::floating_point T>
    T _CubicHermiteSpline<T>::ComputeArcLength(uint32_t subdivisionsPerSegment) const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        const size_t segmentCount = GetSegmentCount();
        if (segmentCount == 0)
        {
            return zero;
        }

        const uint32_t safeSubdivisions = std::max(1u, subdivisionsPerSegment);
        const size_t totalSteps = segmentCount * static_cast<size_t>(safeSubdivisions);
        const T invSteps = static_cast<T>(1) / static_cast<T>(totalSteps);

        T totalLength = zero;
        _Vec3<T> previousPoint = Evaluate(zero);
        for (size_t step = 1; step <= totalSteps; ++step)
        {
            const T u = static_cast<T>(step) * invSteps;
            const _Vec3<T> currentPoint = Evaluate(u);
            totalLength += (currentPoint - previousPoint).Length();
            previousPoint = currentPoint;
        }
        return totalLength;
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::EvaluateSegment(
        const _Vec3<T>& p0,
        const _Vec3<T>& m0,
        const _Vec3<T>& p1,
        const _Vec3<T>& m1,
        T t
    ) noexcept
    {
        constexpr T one   = static_cast<T>(1);
        constexpr T two   = static_cast<T>(2);
        constexpr T three = static_cast<T>(3);

        const T t2 = t * t;
        const T t3 = t2 * t;

        const T h00 = two * t3 - three * t2 + one;
        const T h10 = t3 - two * t2 + t;
        const T h01 = -two * t3 + three * t2;
        const T h11 = t3 - t2;

        return p0 * h00 + m0 * h10 + p1 * h01 + m1 * h11;
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::EvaluateSegmentDerivative(
        const _Vec3<T>& p0,
        const _Vec3<T>& m0,
        const _Vec3<T>& p1,
        const _Vec3<T>& m1,
        T t
    ) noexcept
    {
        constexpr T one   = static_cast<T>(1);
        constexpr T two   = static_cast<T>(2);
        constexpr T three = static_cast<T>(3);
        constexpr T four  = static_cast<T>(4);
        constexpr T six   = static_cast<T>(6);

        const T t2 = t * t;

        const T dh00 = six * t2 - six * t;
        const T dh10 = three * t2 - four * t + one;
        const T dh01 = -six * t2 + six * t;
        const T dh11 = three * t2 - two * t;

        return p0 * dh00 + m0 * dh10 + p1 * dh01 + m1 * dh11;
    }

    template <std::floating_point T>
    _Vec3<T> _CubicHermiteSpline<T>::EvaluateSegmentSecondDerivative(
        const _Vec3<T>& p0,
        const _Vec3<T>& m0,
        const _Vec3<T>& p1,
        const _Vec3<T>& m1,
        T t
    ) noexcept
    {
        constexpr T two    = static_cast<T>(2);
        constexpr T four   = static_cast<T>(4);
        constexpr T six    = static_cast<T>(6);
        constexpr T twelve = static_cast<T>(12);

        const T ddh00 = twelve * t - six;
        const T ddh10 = six * t - four;
        const T ddh01 = -twelve * t + six;
        const T ddh11 = six * t - two;

        return p0 * ddh00 + m0 * ddh10 + p1 * ddh01 + m1 * ddh11;
    }

    // --- _CatmullRomSpline ---

    template <std::floating_point T>
    _CatmullRomSpline<T>::_CatmullRomSpline(
        std::vector<_Vec3<T>> controlPoints,
        SplineParameterisation parameterisation,
        bool closed
    ) noexcept
        : m_points(std::move(controlPoints))
        , m_parameterisation(parameterisation)
        , m_closed(closed)
    {
    }

    template <std::floating_point T>
    void _CatmullRomSpline<T>::AddPoint(const _Vec3<T>& point)
    {
        m_points.push_back(point);
    }

    template <std::floating_point T>
    void _CatmullRomSpline<T>::SetPoints(std::span<const _Vec3<T>> points)
    {
        m_points.assign(points.begin(), points.end());
    }

    template <std::floating_point T>
    size_t _CatmullRomSpline<T>::GetSegmentCount() const noexcept
    {
        if (m_points.size() < 2)
        {
            return 0;
        }
        return m_closed ? m_points.size() : (m_points.size() - 1);
    }

    template <std::floating_point T>
    T _CatmullRomSpline<T>::ComputeKnotStep(const _Vec3<T>& a, const _Vec3<T>& b) const noexcept
    {
        constexpr T one        = static_cast<T>(1);
        constexpr T half       = static_cast<T>(0.5);
        constexpr T minStep    = static_cast<T>(1e-6);

        if (m_parameterisation == SplineParameterisation::Uniform)
        {
            return one;
        }

        const T distSq = (b - a).LengthSquared();
        if (distSq <= minStep * minStep)
        {
            return minStep;
        }

        if (m_parameterisation == SplineParameterisation::Centripetal)
        {
            return std::max(minStep, std::pow(distSq, static_cast<T>(0.25)));
        }

        // Chordal (alpha = 1.0): sqrt(distSq)
        return std::max(minStep, std::sqrt(distSq));
    }

    template <std::floating_point T>
    _Vec3<T> _CatmullRomSpline<T>::EvaluateSegmentBarryGoldman(
        const _Vec3<T>& p0,
        const _Vec3<T>& p1,
        const _Vec3<T>& p2,
        const _Vec3<T>& p3,
        T localT,
        _Vec3<T>* outDerivative
    ) const noexcept
    {
        // Barry-Goldman pyramidal evaluation supporting uniform, centripetal, and chordal knot intervals
        const T t0 = static_cast<T>(0);
        const T t1 = t0 + ComputeKnotStep(p0, p1);
        const T t2 = t1 + ComputeKnotStep(p1, p2);
        const T t3 = t2 + ComputeKnotStep(p2, p3);

        const T span12 = t2 - t1;
        const T t = t1 + localT * span12;

        const T inv10 = static_cast<T>(1) / (t1 - t0);
        const T inv21 = static_cast<T>(1) / span12;
        const T inv32 = static_cast<T>(1) / (t3 - t2);
        const T inv20 = static_cast<T>(1) / (t2 - t0);
        const T inv31 = static_cast<T>(1) / (t3 - t1);

        const _Vec3<T> a1 = p0 * ((t1 - t) * inv10) + p1 * ((t - t0) * inv10);
        const _Vec3<T> a2 = p1 * ((t2 - t) * inv21) + p2 * ((t - t1) * inv21);
        const _Vec3<T> a3 = p2 * ((t3 - t) * inv32) + p3 * ((t - t2) * inv32);

        const _Vec3<T> b1 = a1 * ((t2 - t) * inv20) + a2 * ((t - t0) * inv20);
        const _Vec3<T> b2 = a2 * ((t3 - t) * inv31) + a3 * ((t - t1) * inv31);

        const _Vec3<T> c = b1 * ((t2 - t) * inv21) + b2 * ((t - t1) * inv21);

        if (outDerivative)
        {
            const _Vec3<T> da1 = (p1 - p0) * inv10;
            const _Vec3<T> da2 = (p2 - p1) * inv21;
            const _Vec3<T> da3 = (p3 - p2) * inv32;

            const _Vec3<T> db1 = (a2 - a1) * inv20 + da1 * ((t2 - t) * inv20) + da2 * ((t - t0) * inv20);
            const _Vec3<T> db2 = (a3 - a2) * inv31 + da2 * ((t3 - t) * inv31) + da3 * ((t - t1) * inv31);

            const _Vec3<T> dcDt = (b2 - b1) * inv21 + db1 * ((t2 - t) * inv21) + db2 * ((t - t1) * inv21);
            *outDerivative = dcDt * span12;
        }

        return c;
    }

    template <std::floating_point T>
    _Vec3<T> _CatmullRomSpline<T>::Evaluate(T u) const noexcept
    {
        if (m_points.empty())
        {
            return _Vec3<T>::Zero();
        }
        if (m_points.size() == 1)
        {
            return m_points[0];
        }

        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        const size_t segmentCount = GetSegmentCount();
        const T normalised = m_closed ? WrapUnitParameter(u) : Clamp(u, zero, one);
        const T scaled = normalised * static_cast<T>(segmentCount);
        size_t segIdx = static_cast<size_t>(std::floor(scaled));
        T localT = scaled - static_cast<T>(segIdx);
        if (segIdx >= segmentCount)
        {
            segIdx = segmentCount - 1;
            localT = one;
        }

        const size_t n = m_points.size();
        _Vec3<T> p0{};
        _Vec3<T> p1{};
        _Vec3<T> p2{};
        _Vec3<T> p3{};

        if (m_closed)
        {
            p0 = m_points[(segIdx + n - 1) % n];
            p1 = m_points[segIdx];
            p2 = m_points[(segIdx + 1) % n];
            p3 = m_points[(segIdx + 2) % n];
        }
        else
        {
            p1 = m_points[segIdx];
            p2 = m_points[segIdx + 1];
            p0 = (segIdx == 0) ? (p1 + (p1 - p2)) : m_points[segIdx - 1];
            p3 = (segIdx + 2 >= n) ? (p2 + (p2 - p1)) : m_points[segIdx + 2];
        }

        return EvaluateSegmentBarryGoldman(p0, p1, p2, p3, localT, nullptr);
    }

    template <std::floating_point T>
    _Vec3<T> _CatmullRomSpline<T>::EvaluateDerivative(T u) const noexcept
    {
        if (m_points.size() < 2)
        {
            return _Vec3<T>::Zero();
        }

        constexpr T zero = static_cast<T>(0);
        constexpr T one  = static_cast<T>(1);

        const size_t segmentCount = GetSegmentCount();
        const T normalised = m_closed ? WrapUnitParameter(u) : Clamp(u, zero, one);
        const T scaled = normalised * static_cast<T>(segmentCount);
        size_t segIdx = static_cast<size_t>(std::floor(scaled));
        T localT = scaled - static_cast<T>(segIdx);
        if (segIdx >= segmentCount)
        {
            segIdx = segmentCount - 1;
            localT = one;
        }

        const size_t n = m_points.size();
        _Vec3<T> p0{};
        _Vec3<T> p1{};
        _Vec3<T> p2{};
        _Vec3<T> p3{};

        if (m_closed)
        {
            p0 = m_points[(segIdx + n - 1) % n];
            p1 = m_points[segIdx];
            p2 = m_points[(segIdx + 1) % n];
            p3 = m_points[(segIdx + 2) % n];
        }
        else
        {
            p1 = m_points[segIdx];
            p2 = m_points[segIdx + 1];
            p0 = (segIdx == 0) ? (p1 + (p1 - p2)) : m_points[segIdx - 1];
            p3 = (segIdx + 2 >= n) ? (p2 + (p2 - p1)) : m_points[segIdx + 2];
        }

        _Vec3<T> derivative{};
        (void)EvaluateSegmentBarryGoldman(p0, p1, p2, p3, localT, &derivative);
        return derivative * static_cast<T>(segmentCount);
    }

    template <std::floating_point T>
    std::vector<_Vec3<T>> _CatmullRomSpline<T>::Sample(uint32_t subdivisionsPerSegment) const
    {
        std::vector<_Vec3<T>> samples;
        if (m_points.empty())
        {
            return samples;
        }
        if (m_points.size() == 1)
        {
            samples.push_back(m_points[0]);
            return samples;
        }

        const uint32_t safeSubdivisions = std::max(1u, subdivisionsPerSegment);
        const size_t segmentCount = GetSegmentCount();
        const size_t totalSteps = segmentCount * static_cast<size_t>(safeSubdivisions);
        samples.reserve(totalSteps + 1);

        const T invSteps = static_cast<T>(1) / static_cast<T>(totalSteps);
        for (size_t step = 0; step <= totalSteps; ++step)
        {
            samples.push_back(Evaluate(static_cast<T>(step) * invSteps));
        }
        return samples;
    }

    template <std::floating_point T>
    T _CatmullRomSpline<T>::ComputeArcLength(uint32_t subdivisionsPerSegment) const noexcept
    {
        constexpr T zero = static_cast<T>(0);
        const size_t segmentCount = GetSegmentCount();
        if (segmentCount == 0)
        {
            return zero;
        }

        const uint32_t safeSubdivisions = std::max(1u, subdivisionsPerSegment);
        const size_t totalSteps = segmentCount * static_cast<size_t>(safeSubdivisions);
        const T invSteps = static_cast<T>(1) / static_cast<T>(totalSteps);

        T totalLength = zero;
        _Vec3<T> previousPoint = Evaluate(zero);
        for (size_t step = 1; step <= totalSteps; ++step)
        {
            const _Vec3<T> currentPoint = Evaluate(static_cast<T>(step) * invSteps);
            totalLength += (currentPoint - previousPoint).Length();
            previousPoint = currentPoint;
        }
        return totalLength;
    }

    template <std::floating_point T>
    _CubicHermiteSpline<T> _CatmullRomSpline<T>::ToHermiteSpline() const
    {
        _CubicHermiteSpline<T> hermite({}, m_closed);
        const size_t n = m_points.size();
        if (n == 0)
        {
            return hermite;
        }
        if (n == 1)
        {
            hermite.AddKnot(m_points[0], _Vec3<T>::Zero());
            return hermite;
        }

        hermite.Reserve(n);
        const T segmentCount = static_cast<T>(GetSegmentCount());
        const T invCount = static_cast<T>(1) / segmentCount;
        for (size_t i = 0; i < n; ++i)
        {
            const T u = static_cast<T>(i) * invCount;
            hermite.AddKnot(m_points[i], EvaluateDerivative(u) * invCount);
        }
        return hermite;
    }

    // Explicit template instantiations
    template struct _HermiteKnot<float>;
    template struct _HermiteKnot<double>;
    template class _CubicHermiteSpline<float>;
    template class _CubicHermiteSpline<double>;
    template class _CatmullRomSpline<float>;
    template class _CatmullRomSpline<double>;
}
