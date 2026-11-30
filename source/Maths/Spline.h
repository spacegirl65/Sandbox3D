// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "MathsCommon.h"
#include "Vec3.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Sandbox3D::Maths
{
    // Parameterisation mode for Catmull-Rom spline tangent construction
    enum class SplineParameterisation : uint8_t
    {
        Uniform = 0,
        Centripetal, // alpha = 0.5: cusp-free and non-self-intersecting for orbital arcs and camera paths
        Chordal      // alpha = 1.0
    };

    // Single knot on a piecewise Cubic Hermite spline storing position and explicit outgoing/incoming tangent
    template <std::floating_point T>
    struct _HermiteKnot
    {
        _Vec3<T> position{ _Vec3<T>::Zero() };
        _Vec3<T> tangent{ _Vec3<T>::Zero() };

        constexpr _HermiteKnot() noexcept = default;
        constexpr _HermiteKnot(const _Vec3<T>& inPosition, const _Vec3<T>& inTangent) noexcept
            : position(inPosition)
            , tangent(inTangent)
        {
        }
    };

    using HermiteKnot  = _HermiteKnot<float>;
    using HermiteKnotD = _HermiteKnot<double>;

    // Piecewise Cubic Hermite spline for orbital trajectory arcs (exact position + velocity knots) and camera paths
    template <std::floating_point T>
    class _CubicHermiteSpline
    {
    public:
        using Knot = _HermiteKnot<T>;

        _CubicHermiteSpline() noexcept = default;
        explicit _CubicHermiteSpline(std::vector<Knot> knots, bool closed = false) noexcept;

        // Knot management
        void Clear() noexcept { m_knots.clear(); }
        void Reserve(size_t count) { m_knots.reserve(count); }
        void AddKnot(const _Vec3<T>& position, const _Vec3<T>& tangent);
        void AddKnot(const Knot& knot);
        void SetKnots(std::span<const Knot> knots);
        void SetClosed(bool closed) noexcept { m_closed = closed; }

        [[nodiscard]] bool IsClosed() const noexcept { return m_closed; }
        [[nodiscard]] bool IsEmpty() const noexcept { return m_knots.empty(); }
        [[nodiscard]] size_t GetKnotCount() const noexcept { return m_knots.size(); }
        [[nodiscard]] size_t GetSegmentCount() const noexcept;
        [[nodiscard]] std::span<const Knot> GetKnots() const noexcept { return m_knots; }

        // Normalised parameter u in [0, 1] across the full spline
        [[nodiscard]] _Vec3<T> Evaluate(T u) const noexcept;
        [[nodiscard]] _Vec3<T> EvaluateDerivative(T u) const noexcept;
        [[nodiscard]] _Vec3<T> EvaluateSecondDerivative(T u) const noexcept;

        // Samples the spline uniformly by parameter and estimates total arc length via Simpson/chord quadrature
        [[nodiscard]] std::vector<_Vec3<T>> Sample(uint32_t subdivisionsPerSegment = 16u) const;
        [[nodiscard]] T ComputeArcLength(uint32_t subdivisionsPerSegment = 16u) const noexcept;

        // Direct single-segment Cubic Hermite evaluation for local t in [0, 1]
        [[nodiscard]] static _Vec3<T> EvaluateSegment(
            const _Vec3<T>& p0,
            const _Vec3<T>& m0,
            const _Vec3<T>& p1,
            const _Vec3<T>& m1,
            T t
        ) noexcept;

        [[nodiscard]] static _Vec3<T> EvaluateSegmentDerivative(
            const _Vec3<T>& p0,
            const _Vec3<T>& m0,
            const _Vec3<T>& p1,
            const _Vec3<T>& m1,
            T t
        ) noexcept;

        [[nodiscard]] static _Vec3<T> EvaluateSegmentSecondDerivative(
            const _Vec3<T>& p0,
            const _Vec3<T>& m0,
            const _Vec3<T>& p1,
            const _Vec3<T>& m1,
            T t
        ) noexcept;

    private:
        void ResolveSegment(T u, size_t& outSegmentIndex, T& outLocalT) const noexcept;

    private:
        std::vector<Knot> m_knots{};
        bool              m_closed{ false };
    };

    using CubicHermiteSpline  = _CubicHermiteSpline<float>;
    using CubicHermiteSplineD = _CubicHermiteSpline<double>;

    // Smooth interpolating Catmull-Rom spline supporting Uniform, Centripetal, and Chordal parameterisations
    template <std::floating_point T>
    class _CatmullRomSpline
    {
    public:
        _CatmullRomSpline() noexcept = default;
        explicit _CatmullRomSpline(
            std::vector<_Vec3<T>> controlPoints,
            SplineParameterisation parameterisation = SplineParameterisation::Centripetal,
            bool closed = false
        ) noexcept;

        // Control point management
        void Clear() noexcept { m_points.clear(); }
        void Reserve(size_t count) { m_points.reserve(count); }
        void AddPoint(const _Vec3<T>& point);
        void SetPoints(std::span<const _Vec3<T>> points);
        void SetParameterisation(SplineParameterisation parameterisation) noexcept { m_parameterisation = parameterisation; }
        void SetClosed(bool closed) noexcept { m_closed = closed; }

        [[nodiscard]] SplineParameterisation GetParameterisation() const noexcept { return m_parameterisation; }
        [[nodiscard]] bool IsClosed() const noexcept { return m_closed; }
        [[nodiscard]] bool IsEmpty() const noexcept { return m_points.empty(); }
        [[nodiscard]] size_t GetPointCount() const noexcept { return m_points.size(); }
        [[nodiscard]] size_t GetSegmentCount() const noexcept;
        [[nodiscard]] std::span<const _Vec3<T>> GetPoints() const noexcept { return m_points; }

        // Normalised parameter u in [0, 1] across the full spline
        [[nodiscard]] _Vec3<T> Evaluate(T u) const noexcept;
        [[nodiscard]] _Vec3<T> EvaluateDerivative(T u) const noexcept;
        [[nodiscard]] std::vector<_Vec3<T>> Sample(uint32_t subdivisionsPerSegment = 16u) const;
        [[nodiscard]] T ComputeArcLength(uint32_t subdivisionsPerSegment = 16u) const noexcept;

        // Converts the Catmull-Rom control points into an equivalent Cubic Hermite spline
        [[nodiscard]] _CubicHermiteSpline<T> ToHermiteSpline() const;

    private:
        [[nodiscard]] T ComputeKnotStep(const _Vec3<T>& a, const _Vec3<T>& b) const noexcept;
        [[nodiscard]] _Vec3<T> EvaluateSegmentBarryGoldman(
            const _Vec3<T>& p0,
            const _Vec3<T>& p1,
            const _Vec3<T>& p2,
            const _Vec3<T>& p3,
            T localT,
            _Vec3<T>* outDerivative = nullptr
        ) const noexcept;

    private:
        std::vector<_Vec3<T>>  m_points{};
        SplineParameterisation m_parameterisation{ SplineParameterisation::Centripetal };
        bool                   m_closed{ false };
    };

    using CatmullRomSpline  = _CatmullRomSpline<float>;
    using CatmullRomSplineD = _CatmullRomSpline<double>;
}
