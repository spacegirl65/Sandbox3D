// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "MathsCommon.h"
#include "Vec3.h"

#include <cstdint>
#include <span>
#include <vector>

namespace Sandbox3D::Maths
{
    // Parameterisation mode for Catmull-Rom spline knot spacing
    enum class SplineParameterisation : uint8_t
    {
        Uniform = 0,
        Centripetal, // Exponent 0.5: cusp-free and non-self-intersecting for orbital arcs and camera paths
        Chordal      // Exponent 1.0: chord-length spacing
    };

    // Single knot on a piecewise Cubic Hermite spline supporting both symmetric and split incoming/outgoing tangents
    template <std::floating_point T>
    struct _HermiteKnot
    {
        _Vec3<T> position{ _Vec3<T>::Zero() };
        _Vec3<T> incomingTangent{ _Vec3<T>::Zero() };
        _Vec3<T> outgoingTangent{ _Vec3<T>::Zero() };

        constexpr _HermiteKnot() noexcept = default;

        constexpr _HermiteKnot(const _Vec3<T>& inPosition, const _Vec3<T>& symmetricTangent) noexcept
            : position(inPosition)
            , incomingTangent(symmetricTangent)
            , outgoingTangent(symmetricTangent)
        {
        }

        constexpr _HermiteKnot(
            const _Vec3<T>& inPosition,
            const _Vec3<T>& inIncomingTangent,
            const _Vec3<T>& inOutgoingTangent
        ) noexcept
            : position(inPosition)
            , incomingTangent(inIncomingTangent)
            , outgoingTangent(inOutgoingTangent)
        {
        }

        template <std::floating_point U>
        constexpr explicit _HermiteKnot(const _HermiteKnot<U>& other) noexcept
            : position(other.position)
            , incomingTangent(other.incomingTangent)
            , outgoingTangent(other.outgoingTangent)
        {
        }

        [[nodiscard]] bool operator==(const _HermiteKnot& rhs) const noexcept
        {
            return position == rhs.position
                && incomingTangent == rhs.incomingTangent
                && outgoingTangent == rhs.outgoingTangent;
        }

        [[nodiscard]] bool operator!=(const _HermiteKnot& rhs) const noexcept { return !(*this == rhs); }
    };

    using HermiteKnot  = _HermiteKnot<float>;
    using HermiteKnotD = _HermiteKnot<double>;

    // Piecewise Cubic Hermite spline for orbital trajectory arcs and camera paths
    template <std::floating_point T>
    class _CubicHermiteSpline
    {
    public:
        using Knot = _HermiteKnot<T>;

        static constexpr uint32_t DefaultSubdivisionsPerSegment = 16u;

        _CubicHermiteSpline() noexcept = default;
        explicit _CubicHermiteSpline(std::vector<Knot> knots, bool closed = false) noexcept;

        template <std::floating_point U>
        explicit _CubicHermiteSpline(const _CubicHermiteSpline<U>& other)
            : m_closed(other.IsClosed())
        {
            const auto otherKnots = other.GetKnots();
            m_knots.reserve(otherKnots.size());
            for (const auto& knot : otherKnots)
            {
                m_knots.emplace_back(knot);
            }
        }

        // Knot management
        void Clear() noexcept { m_knots.clear(); }
        void Reserve(size_t count) { m_knots.reserve(count); }
        void AddKnot(const _Vec3<T>& position, const _Vec3<T>& symmetricTangent);
        void AddKnot(const _Vec3<T>& position, const _Vec3<T>& incomingTangent, const _Vec3<T>& outgoingTangent);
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

        // Uniform parameter sampling and 5-point Gauss-Legendre arc-length integration
        [[nodiscard]] std::vector<_Vec3<T>> Sample(uint32_t subdivisionsPerSegment = DefaultSubdivisionsPerSegment) const;
        [[nodiscard]] T ComputeArcLength(uint32_t subdivisionsPerSegment = DefaultSubdivisionsPerSegment) const noexcept;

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

        [[nodiscard]] bool operator==(const _CubicHermiteSpline& rhs) const noexcept;
        [[nodiscard]] bool operator!=(const _CubicHermiteSpline& rhs) const noexcept { return !(*this == rhs); }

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
        static constexpr uint32_t DefaultSubdivisionsPerSegment = 16u;

        _CatmullRomSpline() noexcept = default;
        explicit _CatmullRomSpline(
            std::vector<_Vec3<T>> controlPoints,
            SplineParameterisation parameterisation = SplineParameterisation::Centripetal,
            bool closed = false
        ) noexcept;

        template <std::floating_point U>
        explicit _CatmullRomSpline(const _CatmullRomSpline<U>& other)
            : m_parameterisation(other.GetParameterisation())
            , m_closed(other.IsClosed())
        {
            const auto otherPoints = other.GetPoints();
            m_points.reserve(otherPoints.size());
            for (const auto& pt : otherPoints)
            {
                m_points.emplace_back(pt);
            }
        }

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
        [[nodiscard]] _Vec3<T> EvaluateSecondDerivative(T u) const noexcept;
        [[nodiscard]] std::vector<_Vec3<T>> Sample(uint32_t subdivisionsPerSegment = DefaultSubdivisionsPerSegment) const;
        [[nodiscard]] T ComputeArcLength(uint32_t subdivisionsPerSegment = DefaultSubdivisionsPerSegment) const noexcept;

        // Converts the Catmull-Rom spline into an exact algebraic Cubic Hermite spline across all parameterisations
        [[nodiscard]] _CubicHermiteSpline<T> ToHermiteSpline() const;

        [[nodiscard]] bool operator==(const _CatmullRomSpline& rhs) const noexcept;
        [[nodiscard]] bool operator!=(const _CatmullRomSpline& rhs) const noexcept { return !(*this == rhs); }

    private:
        void ResolveControlQuad(
            size_t segmentIndex,
            _Vec3<T>& outP0,
            _Vec3<T>& outP1,
            _Vec3<T>& outP2,
            _Vec3<T>& outP3
        ) const noexcept;

        void ResolveSegmentParameter(T u, size_t& outSegmentIndex, T& outLocalT) const noexcept;
        [[nodiscard]] T ComputeKnotStep(const _Vec3<T>& a, const _Vec3<T>& b) const noexcept;

        [[nodiscard]] _Vec3<T> EvaluateSegmentBarryGoldman(
            const _Vec3<T>& p0,
            const _Vec3<T>& p1,
            const _Vec3<T>& p2,
            const _Vec3<T>& p3,
            T localT,
            _Vec3<T>* outFirstDerivative = nullptr,
            _Vec3<T>* outSecondDerivative = nullptr
        ) const noexcept;

    private:
        std::vector<_Vec3<T>>  m_points{};
        SplineParameterisation m_parameterisation{ SplineParameterisation::Centripetal };
        bool                   m_closed{ false };
    };

    using CatmullRomSpline  = _CatmullRomSpline<float>;
    using CatmullRomSplineD = _CatmullRomSpline<double>;
}
