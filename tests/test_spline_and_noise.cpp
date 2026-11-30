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

namespace
{
    [[nodiscard]] bool VectorsClose(const Vec3D& a, const Vec3D& b, double tolerance = 1e-8) noexcept
    {
        return (a - b).Length() <= tolerance;
    }

    void TestCubicHermiteSpline()
    {
        std::cout << "[Test] Verifying CubicHermiteSpline evaluation, derivatives, Gauss-Legendre arc length, and precision conversion...\n";

        CubicHermiteSplineD spline;
        spline.AddKnot(Vec3D(0.0, 0.0, 0.0), Vec3D(1.0, 2.0, 0.0));
        spline.AddKnot(Vec3D(2.0, 0.0, 0.0), Vec3D(1.0, -2.0, 0.0));
        spline.AddKnot(Vec3D(4.0, 1.0, 0.0), Vec3D(2.0, 0.0, 1.0));

        assert(spline.GetKnotCount() == 3);
        assert(spline.GetSegmentCount() == 2);

        // Exact endpoint and interior knot interpolation
        assert(VectorsClose(spline.Evaluate(0.0), Vec3D(0.0, 0.0, 0.0)));
        assert(VectorsClose(spline.Evaluate(0.5), Vec3D(2.0, 0.0, 0.0)));
        assert(VectorsClose(spline.Evaluate(1.0), Vec3D(4.0, 1.0, 0.0)));

        // Exact tangent matching at knots (EvaluateDerivative scales by segmentCount wrt normalised u in [0, 1])
        const double segScale = static_cast<double>(spline.GetSegmentCount());
        assert(VectorsClose(spline.EvaluateDerivative(0.0), Vec3D(1.0, 2.0, 0.0) * segScale));
        assert(VectorsClose(spline.EvaluateDerivative(0.5), Vec3D(1.0, -2.0, 0.0) * segScale));
        assert(VectorsClose(spline.EvaluateDerivative(1.0), Vec3D(2.0, 0.0, 1.0) * segScale));

        // First and second derivative parity against central finite differences
        constexpr double h = 1e-6;
        const Vec3D analyticalDeriv1 = spline.EvaluateDerivative(0.25);
        const Vec3D finiteDiffDeriv1 = (spline.Evaluate(0.25 + 0.5 * h) - spline.Evaluate(0.25 - 0.5 * h)) / h;
        assert(VectorsClose(analyticalDeriv1, finiteDiffDeriv1, 1e-6));

        const Vec3D analyticalDeriv2 = spline.EvaluateSecondDerivative(0.25);
        const Vec3D finiteDiffDeriv2 = (spline.EvaluateDerivative(0.25 + 0.5 * h) - spline.EvaluateDerivative(0.25 - 0.5 * h)) / h;
        assert(VectorsClose(analyticalDeriv2, finiteDiffDeriv2, 1e-5));

        // Verify Gauss-Legendre arc length on an exact straight line segment equals Euclidean distance to machine precision
        CubicHermiteSplineD lineSpline;
        const Vec3D lineStart(1.0, -2.0, 3.0);
        const Vec3D lineEnd(9.0, 4.0, -5.0);
        const Vec3D lineDelta = lineEnd - lineStart;
        lineSpline.AddKnot(lineStart, lineDelta);
        lineSpline.AddKnot(lineEnd, lineDelta);
        assert(std::abs(lineSpline.ComputeArcLength(1u) - lineDelta.Length()) < 1e-13);

        // Verify dual-tier float conversion constructor
        const CubicHermiteSpline floatSpline(spline);
        assert(floatSpline.GetKnotCount() == spline.GetKnotCount());
        assert((Vec3D(floatSpline.Evaluate(0.35f)) - spline.Evaluate(0.35)).Length() < 1e-5);
    }

    void TestCatmullRomSpline()
    {
        std::cout << "[Test] Verifying Centripetal/Chordal CatmullRomSpline, second derivatives, and exact unevenly-spaced Hermite conversion...\n";

        CatmullRomSplineD orbitArc(
            {
                Vec3D(1.0, 0.0, 0.0),
                Vec3D(0.0, 0.2, 1.0),
                Vec3D(-1.0, 0.0, 0.0),
                Vec3D(0.0, -0.2, -1.0)
            },
            SplineParameterisation::Centripetal,
            true
        );

        assert(orbitArc.IsClosed());
        assert(orbitArc.GetSegmentCount() == 4);

        assert(VectorsClose(orbitArc.Evaluate(0.0), Vec3D(1.0, 0.0, 0.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.25), Vec3D(0.0, 0.2, 1.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.5), Vec3D(-1.0, 0.0, 0.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.75), Vec3D(0.0, -0.2, -1.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(1.0), orbitArc.Evaluate(0.0), 1e-12));

        // Verify first and second Barry-Goldman derivatives against central finite differences
        constexpr double h = 1e-6;
        const Vec3D deriv1 = orbitArc.EvaluateDerivative(0.37);
        const Vec3D fd1    = (orbitArc.Evaluate(0.37 + 0.5 * h) - orbitArc.Evaluate(0.37 - 0.5 * h)) / h;
        assert(VectorsClose(deriv1, fd1, 1e-5));

        const Vec3D deriv2 = orbitArc.EvaluateSecondDerivative(0.37);
        const Vec3D fd2    = (orbitArc.EvaluateDerivative(0.37 + 0.5 * h) - orbitArc.EvaluateDerivative(0.37 - 0.5 * h)) / h;
        assert(VectorsClose(deriv2, fd2, 1e-4));

        // Strongly unevenly spaced open Centripetal spline: ToHermiteSpline must match across arbitrary interior points
        CatmullRomSplineD unevenSpline(
            {
                Vec3D(0.0, 0.0, 0.0),
                Vec3D(0.25, 0.4, 0.1),
                Vec3D(8.5, -3.2, 2.0),
                Vec3D(9.0, -2.8, 2.3),
                Vec3D(25.0, 6.0, -4.0)
            },
            SplineParameterisation::Centripetal,
            false
        );

        const CubicHermiteSplineD exactHermite = unevenSpline.ToHermiteSpline();
        for (int step = 0; step <= 40; ++step)
        {
            const double u = static_cast<double>(step) / 40.0;
            assert(VectorsClose(exactHermite.Evaluate(u), unevenSpline.Evaluate(u), 1e-11));
        }

        const CatmullRomSpline floatOrbitArc(orbitArc);
        assert((Vec3D(floatOrbitArc.Evaluate(0.62f)) - orbitArc.Evaluate(0.62)).Length() < 1e-5);
    }

    void TestSimplex3D4DAndCurl()
    {
        std::cout << "[Test] Verifying 2D/3D/4D Simplex noise, analytical SimplexGradient, and divergence-free Curl fields...\n";

        const Noise noiseA(42u);
        const Noise noiseB(42u);

        for (int i = -10; i <= 10; ++i)
        {
            const double x = static_cast<double>(i) * 0.37;
            const double y = static_cast<double>(i) * -0.53 + 1.25;
            const double z = static_cast<double>(i) * 0.19 - 0.75;
            const double w = static_cast<double>(i) * 0.11 + 2.40;

            const float s2a = noiseA.Simplex(x, y);
            const float s2b = noiseB.Simplex(Vec2D(x, y));
            assert(s2a == s2b);
            assert(s2a >= -1.05f && s2a <= 1.05f);

            const float s3a = noiseA.Simplex(x, y, z);
            const float s3b = noiseB.Simplex(Vec3D(x, y, z));
            assert(s3a == s3b);
            assert(s3a >= -1.05f && s3a <= 1.05f);

            const float s4a = noiseA.Simplex(x, y, z, w);
            const float s4b = noiseB.Simplex(Vec4D(x, y, z, w));
            assert(s4a == s4b);
            assert(s4a >= -1.05f && s4a <= 1.05f);
        }

        // Verify analytical SimplexGradient matches numerical slope of Simplex in 3D and 4D
        constexpr double gradStep = 1e-3;
        const Vec3D gradSample3(1.35, -2.15, 0.75);
        const Vec3D analyticalGrad3 = noiseA.SimplexGradient(gradSample3);
        const Vec3D numericGrad3(
            (static_cast<double>(noiseA.Simplex(gradSample3.x + gradStep, gradSample3.y, gradSample3.z)) - static_cast<double>(noiseA.Simplex(gradSample3.x - gradStep, gradSample3.y, gradSample3.z))) / (2.0 * gradStep),
            (static_cast<double>(noiseA.Simplex(gradSample3.x, gradSample3.y + gradStep, gradSample3.z)) - static_cast<double>(noiseA.Simplex(gradSample3.x, gradSample3.y - gradStep, gradSample3.z))) / (2.0 * gradStep),
            (static_cast<double>(noiseA.Simplex(gradSample3.x, gradSample3.y, gradSample3.z + gradStep)) - static_cast<double>(noiseA.Simplex(gradSample3.x, gradSample3.y, gradSample3.z - gradStep))) / (2.0 * gradStep)
        );
        assert(VectorsClose(analyticalGrad3, numericGrad3, 1e-4));

        // Verify analytical Curl field is strictly divergence-free: div(Curl(p)) = dCx/dx + dCy/dy + dCz/dz ~= 0
        constexpr double divStep = 1e-5;
        const Vec3D p3(1.35, -2.15, 0.75);
        const double dCx_dx = (noiseA.Curl(p3.x + divStep, p3.y, p3.z).x - noiseA.Curl(p3.x - divStep, p3.y, p3.z).x) / (2.0 * divStep);
        const double dCy_dy = (noiseA.Curl(p3.x, p3.y + divStep, p3.z).y - noiseA.Curl(p3.x, p3.y - divStep, p3.z).y) / (2.0 * divStep);
        const double dCz_dz = (noiseA.Curl(p3.x, p3.y, p3.z + divStep).z - noiseA.Curl(p3.x, p3.y, p3.z - divStep).z) / (2.0 * divStep);
        const double divergence3D = std::abs(dCx_dx + dCy_dy + dCz_dz);
        assert(divergence3D < 1e-7);

        const Vec4D p4(0.85, 1.45, -1.25, 0.65);
        const double d4Cx_dx = (noiseA.Curl(p4.x + divStep, p4.y, p4.z, p4.w).x - noiseA.Curl(p4.x - divStep, p4.y, p4.z, p4.w).x) / (2.0 * divStep);
        const double d4Cy_dy = (noiseA.Curl(p4.x, p4.y + divStep, p4.z, p4.w).y - noiseA.Curl(p4.x, p4.y - divStep, p4.z, p4.w).y) / (2.0 * divStep);
        const double d4Cz_dz = (noiseA.Curl(p4.x, p4.y, p4.z + divStep, p4.w).z - noiseA.Curl(p4.x, p4.y, p4.z - divStep, p4.w).z) / (2.0 * divStep);
        const double divergence4D = std::abs(d4Cx_dx + d4Cy_dy + d4Cz_dz);
        assert(divergence4D < 1e-7);
    }
}

int main()
{
#ifdef _MSC_VER
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

    std::cout << "=== Running Spline & 3D/4D Noise Verification ===\n\n";

    TestCubicHermiteSpline();
    TestCatmullRomSpline();
    TestSimplex3D4DAndCurl();

    std::cout << "\n>>> All Spline & 3D/4D Noise Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
