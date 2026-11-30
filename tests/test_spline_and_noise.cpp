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
        std::cout << "[Test] Verifying CubicHermiteSpline evaluation, derivatives, and arc length...\n";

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

        // Numerical derivative check at midpoint of first segment (u = 0.25 -> local t = 0.5)
        constexpr double h = 1e-6;
        const Vec3D analyticalDeriv = spline.EvaluateDerivative(0.25);
        const Vec3D finiteDiffDeriv = (spline.Evaluate(0.25 + 0.5 * h) - spline.Evaluate(0.25 - 0.5 * h)) / h;
        assert(VectorsClose(analyticalDeriv, finiteDiffDeriv, 1e-6));

        const auto samples = spline.Sample(16u);
        assert(samples.size() == 33);
        assert(spline.ComputeArcLength(64u) > (Vec3D(4.0, 1.0, 0.0) - Vec3D(0.0, 0.0, 0.0)).Length());
    }

    void TestCatmullRomSpline()
    {
        std::cout << "[Test] Verifying Centripetal CatmullRomSpline interpolation, closed loop, and Hermite conversion...\n";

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

        // Closed loop returns smoothly to start at u = 1.0 and passes through all control points
        assert(VectorsClose(orbitArc.Evaluate(0.0), Vec3D(1.0, 0.0, 0.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.25), Vec3D(0.0, 0.2, 1.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.5), Vec3D(-1.0, 0.0, 0.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(0.75), Vec3D(0.0, -0.2, -1.0), 1e-12));
        assert(VectorsClose(orbitArc.Evaluate(1.0), orbitArc.Evaluate(0.0), 1e-12));

        // Verify analytical Barry-Goldman derivative against central finite difference
        constexpr double h = 1e-6;
        const Vec3D deriv = orbitArc.EvaluateDerivative(0.37);
        const Vec3D fd    = (orbitArc.Evaluate(0.37 + 0.5 * h) - orbitArc.Evaluate(0.37 - 0.5 * h)) / h;
        assert(VectorsClose(deriv, fd, 1e-5));

        const CubicHermiteSplineD hermite = orbitArc.ToHermiteSpline();
        assert(hermite.GetKnotCount() == 4);
        assert(VectorsClose(hermite.Evaluate(0.25), orbitArc.Evaluate(0.25), 1e-12));
    }

    void TestSimplex3D4DAndCurl()
    {
        std::cout << "[Test] Verifying 3D/4D Simplex noise and divergence-free 3D/4D Curl fields...\n";

        const Noise noiseA(42u);
        const Noise noiseB(42u);

        // Deterministic seeded evaluation and bounded amplitude check in 3D and 4D
        for (int i = -10; i <= 10; ++i)
        {
            const double x = static_cast<double>(i) * 0.37;
            const double y = static_cast<double>(i) * -0.53 + 1.25;
            const double z = static_cast<double>(i) * 0.19 - 0.75;
            const double w = static_cast<double>(i) * 0.11 + 2.40;

            const float s3a = noiseA.Simplex(x, y, z);
            const float s3b = noiseB.Simplex(Vec3D(x, y, z));
            assert(s3a == s3b);
            assert(s3a >= -1.05f && s3a <= 1.05f);

            const float s4a = noiseA.Simplex(x, y, z, w);
            const float s4b = noiseB.Simplex(Vec4D(x, y, z, w));
            assert(s4a == s4b);
            assert(s4a >= -1.05f && s4a <= 1.05f);
        }

        // Verify divergence-free property: div(Curl(p)) = dCx/dx + dCy/dy + dCz/dz ~= 0
        constexpr double sampleStep = 1e-3;
        constexpr double curlEps    = 1e-3;
        const Vec3D p3(1.35, -2.15, 0.75);
        const double dCx_dx = (noiseA.Curl(Vec3D(p3.x + sampleStep, p3.y, p3.z), curlEps).x - noiseA.Curl(Vec3D(p3.x - sampleStep, p3.y, p3.z), curlEps).x) / (2.0 * sampleStep);
        const double dCy_dy = (noiseA.Curl(Vec3D(p3.x, p3.y + sampleStep, p3.z), curlEps).y - noiseA.Curl(Vec3D(p3.x, p3.y - sampleStep, p3.z), curlEps).y) / (2.0 * sampleStep);
        const double dCz_dz = (noiseA.Curl(Vec3D(p3.x, p3.y, p3.z + sampleStep), curlEps).z - noiseA.Curl(Vec3D(p3.x, p3.y, p3.z - sampleStep), curlEps).z) / (2.0 * sampleStep);
        const double divergence3D = std::abs(dCx_dx + dCy_dy + dCz_dz);
        assert(divergence3D < 1e-2);

        const Vec4D p4(0.85, 1.45, -1.25, 0.65);
        const double d4Cx_dx = (noiseA.Curl(Vec4D(p4.x + sampleStep, p4.y, p4.z, p4.w), curlEps).x - noiseA.Curl(Vec4D(p4.x - sampleStep, p4.y, p4.z, p4.w), curlEps).x) / (2.0 * sampleStep);
        const double d4Cy_dy = (noiseA.Curl(Vec4D(p4.x, p4.y + sampleStep, p4.z, p4.w), curlEps).y - noiseA.Curl(Vec4D(p4.x, p4.y - sampleStep, p4.z, p4.w), curlEps).y) / (2.0 * sampleStep);
        const double d4Cz_dz = (noiseA.Curl(Vec4D(p4.x, p4.y, p4.z + sampleStep, p4.w), curlEps).z - noiseA.Curl(Vec4D(p4.x, p4.y, p4.z - sampleStep, p4.w), curlEps).z) / (2.0 * sampleStep);
        const double divergence4D = std::abs(d4Cx_dx + d4Cy_dy + d4Cz_dz);
        assert(divergence4D < 1e-2);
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
