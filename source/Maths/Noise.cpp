// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Noise.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace Sandbox3D::Maths
{
    const Noise Noise::s_defaultInstance{ 1337u };

    Noise::Noise(uint32_t seed)
    {
        SetSeed(seed);
    }

    void Noise::SetSeed(uint32_t seed)
    {
        m_seed = seed;

        // Initialise permutation table with linear progression 0..255
        for (uint32_t i = 0; i < 256; ++i)
        {
            m_perm[i] = static_cast<uint8_t>(i);
        }

        // Deterministic linear congruential shuffle
        uint32_t state = (seed != 0) ? seed : 1337u;
        auto nextRand = [&state]() -> uint32_t {
            state = state * 1664525u + 1013904223u;
            return state;
        };

        for (int i = 255; i > 0; --i)
        {
            const int j = static_cast<int>(nextRand() % static_cast<uint32_t>(i + 1));
            std::swap(m_perm[i], m_perm[j]);
        }

        // Duplicate table for overflow without modulo
        for (uint32_t i = 0; i < 256; ++i)
        {
            m_perm[256 + i] = m_perm[i];
        }
    }

    float Noise::Grad2D(uint8_t hash, float x, float y) noexcept
    {
        constexpr float S = 1.41421356f;
        static constexpr struct { float gx, gy; } Gradients[8] = {
            {  1.0f,  1.0f },
            { -1.0f,  1.0f },
            {  1.0f, -1.0f },
            { -1.0f, -1.0f },
            {     S,  0.0f },
            {    -S,  0.0f },
            {  0.0f,     S },
            {  0.0f,    -S }
        };
        const auto& g = Gradients[hash & 7];
        return g.gx * x + g.gy * y;
    }

    float Noise::Grad3D(uint8_t hash, float x, float y, float z) noexcept
    {
        const int h = hash & 15;
        const float u = (h < 8) ? x : y;
        const float v = (h < 4) ? y : ((h == 12 || h == 14) ? x : z);
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
    }

    float Noise::Grad4D(uint8_t hash, float x, float y, float z, float w) noexcept
    {
        // Thirty-two uniform edge-midpoint gradients on the 4-hypercube (Gustavson)
        constexpr int mask4D         = 31;
        constexpr int omitXThreshold = 24;
        constexpr int omitYThreshold = 16;
        constexpr int omitZThreshold = 8;

        const int h   = hash & mask4D;
        const float u = (h < omitXThreshold) ? x : y;
        const float v = (h < omitYThreshold) ? y : z;
        const float s = (h < omitZThreshold) ? z : w;
        return ((h & 1) ? -u : u) + ((h & 2) ? -v : v) + ((h & 4) ? -s : s);
    }

    uint32_t Noise::HashCoords(int64_t x, int64_t y) const noexcept
    {
        const uint32_t ux = static_cast<uint32_t>(x ^ (x >> 32));
        const uint32_t uy = static_cast<uint32_t>(y ^ (y >> 32));
        uint32_t h = ux * 374761393u + uy * 668265263u + m_seed * 1274126177u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }

    uint32_t Noise::HashCoords(int64_t x, int64_t y, int64_t z) const noexcept
    {
        const uint32_t ux = static_cast<uint32_t>(x ^ (x >> 32));
        const uint32_t uy = static_cast<uint32_t>(y ^ (y >> 32));
        const uint32_t uz = static_cast<uint32_t>(z ^ (z >> 32));
        uint32_t h = ux * 374761393u + uy * 668265263u + uz * 1103515245u + m_seed * 1274126177u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }

    // Ken Perlin's improved gradient noise implementation

    float Noise::Perlin(float x) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const float xf = x - static_cast<float>(xi);
        const int32_t X = xi & 255;
        const float u = Fade(xf);

        const float g0 = Grad1D(m_perm[X], xf);
        const float g1 = Grad1D(m_perm[X + 1], xf - 1.0f);

        return Lerp(g0, g1, u);
    }

    float Noise::Perlin(double x) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const float xf = static_cast<float>(x - static_cast<double>(xi));
        const int32_t X = static_cast<int32_t>(xi & 255);
        const float u = Fade(xf);

        const float g0 = Grad1D(m_perm[X], xf);
        const float g1 = Grad1D(m_perm[X + 1], xf - 1.0f);

        return Lerp(g0, g1, u);
    }

    float Noise::Perlin(float x, float y) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));
        const float xf = x - static_cast<float>(xi);
        const float yf = y - static_cast<float>(yi);
        const int32_t X = xi & 255;
        const int32_t Y = yi & 255;

        const float u = Fade(xf);
        const float v = Fade(yf);

        const int32_t A = m_perm[X] + Y;
        const int32_t B = m_perm[X + 1] + Y;

        const float x1 = Lerp(Grad2D(m_perm[A], xf, yf), Grad2D(m_perm[B], xf - 1.0f, yf), u);
        const float x2 = Lerp(Grad2D(m_perm[A + 1], xf, yf - 1.0f), Grad2D(m_perm[B + 1], xf - 1.0f, yf - 1.0f), u);

        return Lerp(x1, x2, v);
    }

    float Noise::Perlin(double x, double y) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));
        const float xf = static_cast<float>(x - static_cast<double>(xi));
        const float yf = static_cast<float>(y - static_cast<double>(yi));
        const int32_t X = static_cast<int32_t>(xi & 255);
        const int32_t Y = static_cast<int32_t>(yi & 255);

        const float u = Fade(xf);
        const float v = Fade(yf);

        const int32_t A = m_perm[X] + Y;
        const int32_t B = m_perm[X + 1] + Y;

        const float x1 = Lerp(Grad2D(m_perm[A], xf, yf), Grad2D(m_perm[B], xf - 1.0f, yf), u);
        const float x2 = Lerp(Grad2D(m_perm[A + 1], xf, yf - 1.0f), Grad2D(m_perm[B + 1], xf - 1.0f, yf - 1.0f), u);

        return Lerp(x1, x2, v);
    }

    float Noise::Perlin(float x, float y, float z) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));
        const int32_t zi = static_cast<int32_t>(std::floor(z));

        const float xf = x - static_cast<float>(xi);
        const float yf = y - static_cast<float>(yi);
        const float zf = z - static_cast<float>(zi);

        const int32_t X = xi & 255;
        const int32_t Y = yi & 255;
        const int32_t Z = zi & 255;

        const float u = Fade(xf);
        const float v = Fade(yf);
        const float w = Fade(zf);

        const int32_t A  = m_perm[X] + Y;
        const int32_t AA = m_perm[A] + Z;
        const int32_t AB = m_perm[A + 1] + Z;
        const int32_t B  = m_perm[X + 1] + Y;
        const int32_t BA = m_perm[B] + Z;
        const int32_t BB = m_perm[B + 1] + Z;

        const float x11 = Grad3D(m_perm[AA], xf, yf, zf);
        const float x12 = Grad3D(m_perm[BA], xf - 1.0f, yf, zf);
        const float x21 = Grad3D(m_perm[AB], xf, yf - 1.0f, zf);
        const float x22 = Grad3D(m_perm[BB], xf - 1.0f, yf - 1.0f, zf);
        const float y1  = Lerp(x11, x12, u);
        const float y2  = Lerp(x21, x22, u);
        const float z1  = Lerp(y1, y2, v);

        const float x31 = Grad3D(m_perm[AA + 1], xf, yf, zf - 1.0f);
        const float x32 = Grad3D(m_perm[BA + 1], xf - 1.0f, yf, zf - 1.0f);
        const float x41 = Grad3D(m_perm[AB + 1], xf, yf - 1.0f, zf - 1.0f);
        const float x42 = Grad3D(m_perm[BB + 1], xf - 1.0f, yf - 1.0f, zf - 1.0f);
        const float y3  = Lerp(x31, x32, u);
        const float y4  = Lerp(x41, x42, u);
        const float z2  = Lerp(y3, y4, v);

        return Lerp(z1, z2, w);
    }

    float Noise::Perlin(double x, double y, double z) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));
        const int64_t zi = static_cast<int64_t>(std::floor(z));

        const float xf = static_cast<float>(x - static_cast<double>(xi));
        const float yf = static_cast<float>(y - static_cast<double>(yi));
        const float zf = static_cast<float>(z - static_cast<double>(zi));

        const int32_t X = static_cast<int32_t>(xi & 255);
        const int32_t Y = static_cast<int32_t>(yi & 255);
        const int32_t Z = static_cast<int32_t>(zi & 255);

        const float u = Fade(xf);
        const float v = Fade(yf);
        const float w = Fade(zf);

        const int32_t A  = m_perm[X] + Y;
        const int32_t AA = m_perm[A] + Z;
        const int32_t AB = m_perm[A + 1] + Z;
        const int32_t B  = m_perm[X + 1] + Y;
        const int32_t BA = m_perm[B] + Z;
        const int32_t BB = m_perm[B + 1] + Z;

        const float x11 = Grad3D(m_perm[AA], xf, yf, zf);
        const float x12 = Grad3D(m_perm[BA], xf - 1.0f, yf, zf);
        const float x21 = Grad3D(m_perm[AB], xf, yf - 1.0f, zf);
        const float x22 = Grad3D(m_perm[BB], xf - 1.0f, yf - 1.0f, zf);
        const float y1  = Lerp(x11, x12, u);
        const float y2  = Lerp(x21, x22, u);
        const float z1  = Lerp(y1, y2, v);

        const float x31 = Grad3D(m_perm[AA + 1], xf, yf, zf - 1.0f);
        const float x32 = Grad3D(m_perm[BA + 1], xf - 1.0f, yf, zf - 1.0f);
        const float x41 = Grad3D(m_perm[AB + 1], xf, yf - 1.0f, zf - 1.0f);
        const float x42 = Grad3D(m_perm[BB + 1], xf - 1.0f, yf - 1.0f, zf - 1.0f);
        const float y3  = Lerp(x31, x32, u);
        const float y4  = Lerp(x41, x42, u);
        const float z2  = Lerp(y3, y4, v);

        return Lerp(z1, z2, w);
    }

    // Simplex lattice noise and analytical spatial gradient / curl implementation

    namespace
    {
        constexpr int32_t PermTableMask              = 255;
        constexpr double  SimplexKernelRadiusSq      = 0.6;
        constexpr double  Simplex3DNormalisation     = 32.0;
        constexpr double  Simplex4DNormalisation     = 27.0;
        constexpr double  KernelDerivativeMultiplier = 8.0;

        // Decorrelated domain offsets for the three vector potential components (Psi_x, Psi_y, Psi_z) in Curl noise
        constexpr double CurlOffsetYx = 31.416;
        constexpr double CurlOffsetYy = 47.853;
        constexpr double CurlOffsetYz = 12.793;
        constexpr double CurlOffsetZx = 73.191;
        constexpr double CurlOffsetZy = 19.647;
        constexpr double CurlOffsetZz = 89.231;

        [[nodiscard]] Vec3D GradientVector3D(uint8_t hash) noexcept
        {
            const int h = hash & 15;
            switch (h)
            {
            case 0:  return Vec3D( 1.0,  1.0,  0.0);
            case 1:  return Vec3D(-1.0,  1.0,  0.0);
            case 2:  return Vec3D( 1.0, -1.0,  0.0);
            case 3:  return Vec3D(-1.0, -1.0,  0.0);
            case 4:  return Vec3D( 1.0,  0.0,  1.0);
            case 5:  return Vec3D(-1.0,  0.0,  1.0);
            case 6:  return Vec3D( 1.0,  0.0, -1.0);
            case 7:  return Vec3D(-1.0,  0.0, -1.0);
            case 8:  return Vec3D( 0.0,  1.0,  1.0);
            case 9:  return Vec3D( 0.0, -1.0,  1.0);
            case 10: return Vec3D( 0.0,  1.0, -1.0);
            case 11: return Vec3D( 0.0, -1.0, -1.0);
            case 12: return Vec3D( 1.0,  1.0,  0.0);
            case 13: return Vec3D( 0.0, -1.0,  1.0);
            case 14: return Vec3D(-1.0,  1.0,  0.0);
            default: return Vec3D( 0.0, -1.0, -1.0);
            }
        }

        [[nodiscard]] Vec4D GradientVector4D(uint8_t hash) noexcept
        {
            constexpr int mask4D         = 31;
            constexpr int omitXThreshold = 24;
            constexpr int omitYThreshold = 16;
            constexpr int omitZThreshold = 8;

            const int h = hash & mask4D;
            const double signBit0 = (h & 1) ? -1.0 : 1.0;
            const double signBit1 = (h & 2) ? -1.0 : 1.0;
            const double signBit2 = (h & 4) ? -1.0 : 1.0;

            if (h < omitZThreshold)
            {
                return Vec4D(signBit0, signBit1, signBit2, 0.0);
            }
            if (h < omitYThreshold)
            {
                return Vec4D(signBit0, signBit1, 0.0, signBit2);
            }
            if (h < omitXThreshold)
            {
                return Vec4D(signBit0, 0.0, signBit1, signBit2);
            }
            return Vec4D(0.0, signBit0, signBit1, signBit2);
        }
    }

    float Noise::Simplex(float x, float y) const noexcept
    {
        // Skewing and unskewing factors for 2D simplex
        constexpr float F2 = 0.36602540378f; // 0.5 * (sqrt(3.0) - 1.0)
        constexpr float G2 = 0.21132486540f; // (3.0 - sqrt(3.0)) / 6.0

        const float s = (x + y) * F2;
        const int32_t i = static_cast<int32_t>(std::floor(x + s));
        const int32_t j = static_cast<int32_t>(std::floor(y + s));

        const float t = static_cast<float>(i + j) * G2;
        const float X0 = static_cast<float>(i) - t;
        const float Y0 = static_cast<float>(j) - t;
        const float x0 = x - X0;
        const float y0 = y - Y0;

        // Determine which simplex triangle we are in
        int32_t i1 = 0;
        int32_t j1 = 0;
        if (x0 > y0)
        {
            i1 = 1;
            j1 = 0;
        }
        else
        {
            i1 = 0;
            j1 = 1;
        }

        const float x1 = x0 - static_cast<float>(i1) + G2;
        const float y1 = y0 - static_cast<float>(j1) + G2;
        const float x2 = x0 - 1.0f + 2.0f * G2;
        const float y2 = y0 - 1.0f + 2.0f * G2;

        const int32_t ii = i & 255;
        const int32_t jj = j & 255;

        // Calculate contribution from the three corners
        float n0 = 0.0f;
        float n1 = 0.0f;
        float n2 = 0.0f;

        float t0 = 0.5f - x0 * x0 - y0 * y0;
        if (t0 > 0.0f)
        {
            t0 *= t0;
            n0 = t0 * t0 * Grad2D(m_perm[ii + m_perm[jj]], x0, y0);
        }

        float t1 = 0.5f - x1 * x1 - y1 * y1;
        if (t1 > 0.0f)
        {
            t1 *= t1;
            n1 = t1 * t1 * Grad2D(m_perm[ii + i1 + m_perm[jj + j1]], x1, y1);
        }

        float t2 = 0.5f - x2 * x2 - y2 * y2;
        if (t2 > 0.0f)
        {
            t2 *= t2;
            n2 = t2 * t2 * Grad2D(m_perm[ii + 1 + m_perm[jj + 1]], x2, y2);
        }

        // Scale result to [-1.0, 1.0]
        return 70.0f * (n0 + n1 + n2);
    }

    float Noise::Simplex(double x, double y) const noexcept
    {
        constexpr double skew2D   = 0.366025403784438647; // 0.5 * (sqrt(3.0) - 1.0)
        constexpr double unskew2D = 0.211324865405187118; // (3.0 - sqrt(3.0)) / 6.0
        constexpr float  g2f      = static_cast<float>(unskew2D);
        constexpr float  kernelR2 = 0.5f;
        constexpr float  scale2D  = 70.0f;

        const double s  = (x + y) * skew2D;
        const int64_t i = static_cast<int64_t>(std::floor(x + s));
        const int64_t j = static_cast<int64_t>(std::floor(y + s));

        const double t = static_cast<double>(i + j) * unskew2D;
        const float x0 = static_cast<float>(x - (static_cast<double>(i) - t));
        const float y0 = static_cast<float>(y - (static_cast<double>(j) - t));

        const int32_t i1 = (x0 > y0) ? 1 : 0;
        const int32_t j1 = (x0 > y0) ? 0 : 1;

        const float x1 = x0 - static_cast<float>(i1) + g2f;
        const float y1 = y0 - static_cast<float>(j1) + g2f;
        const float x2 = x0 - 1.0f + 2.0f * g2f;
        const float y2 = y0 - 1.0f + 2.0f * g2f;

        const int32_t ii = static_cast<int32_t>(i & PermTableMask);
        const int32_t jj = static_cast<int32_t>(j & PermTableMask);

        float n0 = 0.0f;
        float n1 = 0.0f;
        float n2 = 0.0f;

        float t0 = kernelR2 - x0 * x0 - y0 * y0;
        if (t0 > 0.0f) { t0 *= t0; n0 = t0 * t0 * Grad2D(m_perm[ii + m_perm[jj]], x0, y0); }

        float t1 = kernelR2 - x1 * x1 - y1 * y1;
        if (t1 > 0.0f) { t1 *= t1; n1 = t1 * t1 * Grad2D(m_perm[ii + i1 + m_perm[jj + j1]], x1, y1); }

        float t2 = kernelR2 - x2 * x2 - y2 * y2;
        if (t2 > 0.0f) { t2 *= t2; n2 = t2 * t2 * Grad2D(m_perm[ii + 1 + m_perm[jj + 1]], x2, y2); }

        return scale2D * (n0 + n1 + n2);
    }

    float Noise::Simplex(float x, float y, float z) const noexcept
    {
        // Skewing and unskewing factors for 3D simplex
        constexpr float F3 = 1.0f / 3.0f;
        constexpr float G3 = 1.0f / 6.0f;

        const float s = (x + y + z) * F3;
        const int32_t i = static_cast<int32_t>(std::floor(x + s));
        const int32_t j = static_cast<int32_t>(std::floor(y + s));
        const int32_t k = static_cast<int32_t>(std::floor(z + s));

        const float t = static_cast<float>(i + j + k) * G3;
        const float X0 = static_cast<float>(i) - t;
        const float Y0 = static_cast<float>(j) - t;
        const float Z0 = static_cast<float>(k) - t;
        const float x0 = x - X0;
        const float y0 = y - Y0;
        const float z0 = z - Z0;

        int32_t i1, j1, k1;
        int32_t i2, j2, k2;

        if (x0 >= y0)
        {
            if (y0 >= z0)
            {
                i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 1; k2 = 0;
            }
            else if (x0 >= z0)
            {
                i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 0; k2 = 1;
            }
            else
            {
                i1 = 0; j1 = 0; k1 = 1; i2 = 1; j2 = 0; k2 = 1;
            }
        }
        else
        {
            if (y0 < z0)
            {
                i1 = 0; j1 = 0; k1 = 1; i2 = 0; j2 = 1; k2 = 1;
            }
            else if (x0 < z0)
            {
                i1 = 0; j1 = 1; k1 = 0; i2 = 0; j2 = 1; k2 = 1;
            }
            else
            {
                i1 = 0; j1 = 1; k1 = 0; i2 = 1; j2 = 1; k2 = 0;
            }
        }

        const float x1 = x0 - static_cast<float>(i1) + G3;
        const float y1 = y0 - static_cast<float>(j1) + G3;
        const float z1 = z0 - static_cast<float>(k1) + G3;

        const float x2 = x0 - static_cast<float>(i2) + 2.0f * G3;
        const float y2 = y0 - static_cast<float>(j2) + 2.0f * G3;
        const float z2 = z0 - static_cast<float>(k2) + 2.0f * G3;

        const float x3 = x0 - 1.0f + 3.0f * G3;
        const float y3 = y0 - 1.0f + 3.0f * G3;
        const float z3 = z0 - 1.0f + 3.0f * G3;

        const int32_t ii = i & 255;
        const int32_t jj = j & 255;
        const int32_t kk = k & 255;

        float n0 = 0.0f;
        float n1 = 0.0f;
        float n2 = 0.0f;
        float n3 = 0.0f;

        float t0 = 0.6f - x0 * x0 - y0 * y0 - z0 * z0;
        if (t0 > 0.0f)
        {
            t0 *= t0;
            n0 = t0 * t0 * Grad3D(m_perm[ii + m_perm[jj + m_perm[kk]]], x0, y0, z0);
        }

        float t1 = 0.6f - x1 * x1 - y1 * y1 - z1 * z1;
        if (t1 > 0.0f)
        {
            t1 *= t1;
            n1 = t1 * t1 * Grad3D(m_perm[ii + i1 + m_perm[jj + j1 + m_perm[kk + k1]]], x1, y1, z1);
        }

        float t2 = 0.6f - x2 * x2 - y2 * y2 - z2 * z2;
        if (t2 > 0.0f)
        {
            t2 *= t2;
            n2 = t2 * t2 * Grad3D(m_perm[ii + i2 + m_perm[jj + j2 + m_perm[kk + k2]]], x2, y2, z2);
        }

        float t3 = 0.6f - x3 * x3 - y3 * y3 - z3 * z3;
        if (t3 > 0.0f)
        {
            t3 *= t3;
            n3 = t3 * t3 * Grad3D(m_perm[ii + 1 + m_perm[jj + 1 + m_perm[kk + 1]]], x3, y3, z3);
        }

        return 32.0f * (n0 + n1 + n2 + n3);
    }

    float Noise::Simplex(double x, double y, double z) const noexcept
    {
        constexpr double skew3D     = 1.0 / 3.0;
        constexpr double unskew3D   = 1.0 / 6.0;
        constexpr double twoUnskew  = 2.0 * unskew3D;
        constexpr double threeUnskew = 3.0 * unskew3D;

        const double s  = (x + y + z) * skew3D;
        const int64_t i = static_cast<int64_t>(std::floor(x + s));
        const int64_t j = static_cast<int64_t>(std::floor(y + s));
        const int64_t k = static_cast<int64_t>(std::floor(z + s));

        const double t  = static_cast<double>(i + j + k) * unskew3D;
        const double x0 = x - (static_cast<double>(i) - t);
        const double y0 = y - (static_cast<double>(j) - t);
        const double z0 = z - (static_cast<double>(k) - t);

        int32_t i1, j1, k1;
        int32_t i2, j2, k2;

        if (x0 >= y0)
        {
            if (y0 >= z0)      { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
            else if (x0 >= z0) { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 0; k2 = 1; }
            else               { i1 = 0; j1 = 0; k1 = 1; i2 = 1; j2 = 0; k2 = 1; }
        }
        else
        {
            if (y0 < z0)       { i1 = 0; j1 = 0; k1 = 1; i2 = 0; j2 = 1; k2 = 1; }
            else if (x0 < z0)  { i1 = 0; j1 = 1; k1 = 0; i2 = 0; j2 = 1; k2 = 1; }
            else               { i1 = 0; j1 = 1; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
        }

        const double x1 = x0 - static_cast<double>(i1) + unskew3D;
        const double y1 = y0 - static_cast<double>(j1) + unskew3D;
        const double z1 = z0 - static_cast<double>(k1) + unskew3D;

        const double x2 = x0 - static_cast<double>(i2) + twoUnskew;
        const double y2 = y0 - static_cast<double>(j2) + twoUnskew;
        const double z2 = z0 - static_cast<double>(k2) + twoUnskew;

        const double x3 = x0 - 1.0 + threeUnskew;
        const double y3 = y0 - 1.0 + threeUnskew;
        const double z3 = z0 - 1.0 + threeUnskew;

        const int32_t ii = static_cast<int32_t>(i & PermTableMask);
        const int32_t jj = static_cast<int32_t>(j & PermTableMask);
        const int32_t kk = static_cast<int32_t>(k & PermTableMask);

        double sum = 0.0;
        const auto accumulateCorner = [&](uint8_t hash, double cx, double cy, double cz) noexcept
        {
            const double tCorner = SimplexKernelRadiusSq - cx * cx - cy * cy - cz * cz;
            if (tCorner > 0.0)
            {
                const double tSq  = tCorner * tCorner;
                const Vec3D grad  = GradientVector3D(hash);
                sum += (tSq * tSq) * (grad.x * cx + grad.y * cy + grad.z * cz);
            }
        };

        accumulateCorner(m_perm[ii + m_perm[jj + m_perm[kk]]], x0, y0, z0);
        accumulateCorner(m_perm[ii + i1 + m_perm[jj + j1 + m_perm[kk + k1]]], x1, y1, z1);
        accumulateCorner(m_perm[ii + i2 + m_perm[jj + j2 + m_perm[kk + k2]]], x2, y2, z2);
        accumulateCorner(m_perm[ii + 1 + m_perm[jj + 1 + m_perm[kk + 1]]], x3, y3, z3);

        return static_cast<float>(Simplex3DNormalisation * sum);
    }

    float Noise::Simplex(float x, float y, float z, float w) const noexcept
    {
        return Simplex(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z), static_cast<double>(w));
    }

    float Noise::Simplex(double x, double y, double z, double w) const noexcept
    {
        // Skewing and unskewing factors for 4D simplex: F4 = (sqrt(5) - 1) / 4, G4 = (5 - sqrt(5)) / 20
        constexpr double skew4D     = 0.309016994374947451;
        constexpr double unskew4D   = 0.138196601125010515;
        constexpr double twoUnskew  = 2.0 * unskew4D;
        constexpr double threeUnskew = 3.0 * unskew4D;
        constexpr double fourUnskew = 4.0 * unskew4D;
        constexpr int32_t rankFirstThreshold  = 3;
        constexpr int32_t rankSecondThreshold = 2;
        constexpr int32_t rankThirdThreshold  = 1;

        const double s  = (x + y + z + w) * skew4D;
        const int64_t i = static_cast<int64_t>(std::floor(x + s));
        const int64_t j = static_cast<int64_t>(std::floor(y + s));
        const int64_t k = static_cast<int64_t>(std::floor(z + s));
        const int64_t l = static_cast<int64_t>(std::floor(w + s));

        const double t  = static_cast<double>(i + j + k + l) * unskew4D;
        const double x0 = x - (static_cast<double>(i) - t);
        const double y0 = y - (static_cast<double>(j) - t);
        const double z0 = z - (static_cast<double>(k) - t);
        const double w0 = w - (static_cast<double>(l) - t);

        // Rank-order (x0, y0, z0, w0) to determine the 4D simplex traversal path
        int32_t rankX = 0;
        int32_t rankY = 0;
        int32_t rankZ = 0;
        int32_t rankW = 0;

        if (x0 > y0) { ++rankX; } else { ++rankY; }
        if (x0 > z0) { ++rankX; } else { ++rankZ; }
        if (x0 > w0) { ++rankX; } else { ++rankW; }
        if (y0 > z0) { ++rankY; } else { ++rankZ; }
        if (y0 > w0) { ++rankY; } else { ++rankW; }
        if (z0 > w0) { ++rankZ; } else { ++rankW; }

        const int32_t i1 = (rankX >= rankFirstThreshold) ? 1 : 0;
        const int32_t j1 = (rankY >= rankFirstThreshold) ? 1 : 0;
        const int32_t k1 = (rankZ >= rankFirstThreshold) ? 1 : 0;
        const int32_t l1 = (rankW >= rankFirstThreshold) ? 1 : 0;

        const int32_t i2 = (rankX >= rankSecondThreshold) ? 1 : 0;
        const int32_t j2 = (rankY >= rankSecondThreshold) ? 1 : 0;
        const int32_t k2 = (rankZ >= rankSecondThreshold) ? 1 : 0;
        const int32_t l2 = (rankW >= rankSecondThreshold) ? 1 : 0;

        const int32_t i3 = (rankX >= rankThirdThreshold) ? 1 : 0;
        const int32_t j3 = (rankY >= rankThirdThreshold) ? 1 : 0;
        const int32_t k3 = (rankZ >= rankThirdThreshold) ? 1 : 0;
        const int32_t l3 = (rankW >= rankThirdThreshold) ? 1 : 0;

        const double x1 = x0 - static_cast<double>(i1) + unskew4D;
        const double y1 = y0 - static_cast<double>(j1) + unskew4D;
        const double z1 = z0 - static_cast<double>(k1) + unskew4D;
        const double w1 = w0 - static_cast<double>(l1) + unskew4D;

        const double x2 = x0 - static_cast<double>(i2) + twoUnskew;
        const double y2 = y0 - static_cast<double>(j2) + twoUnskew;
        const double z2 = z0 - static_cast<double>(k2) + twoUnskew;
        const double w2 = w0 - static_cast<double>(l2) + twoUnskew;

        const double x3 = x0 - static_cast<double>(i3) + threeUnskew;
        const double y3 = y0 - static_cast<double>(j3) + threeUnskew;
        const double z3 = z0 - static_cast<double>(k3) + threeUnskew;
        const double w3 = w0 - static_cast<double>(l3) + threeUnskew;

        const double x4 = x0 - 1.0 + fourUnskew;
        const double y4 = y0 - 1.0 + fourUnskew;
        const double z4 = z0 - 1.0 + fourUnskew;
        const double w4 = w0 - 1.0 + fourUnskew;

        const int32_t ii = static_cast<int32_t>(i & PermTableMask);
        const int32_t jj = static_cast<int32_t>(j & PermTableMask);
        const int32_t kk = static_cast<int32_t>(k & PermTableMask);
        const int32_t ll = static_cast<int32_t>(l & PermTableMask);

        double sum = 0.0;
        const auto accumulateCorner = [&](uint8_t hash, double cx, double cy, double cz, double cw) noexcept
        {
            const double tCorner = SimplexKernelRadiusSq - cx * cx - cy * cy - cz * cz - cw * cw;
            if (tCorner > 0.0)
            {
                const double tSq  = tCorner * tCorner;
                const Vec4D grad  = GradientVector4D(hash);
                sum += (tSq * tSq) * (grad.x * cx + grad.y * cy + grad.z * cz + grad.w * cw);
            }
        };

        accumulateCorner(m_perm[ii + m_perm[jj + m_perm[kk + m_perm[ll]]]], x0, y0, z0, w0);
        accumulateCorner(m_perm[ii + i1 + m_perm[jj + j1 + m_perm[kk + k1 + m_perm[ll + l1]]]], x1, y1, z1, w1);
        accumulateCorner(m_perm[ii + i2 + m_perm[jj + j2 + m_perm[kk + k2 + m_perm[ll + l2]]]], x2, y2, z2, w2);
        accumulateCorner(m_perm[ii + i3 + m_perm[jj + j3 + m_perm[kk + k3 + m_perm[ll + l3]]]], x3, y3, z3, w3);
        accumulateCorner(m_perm[ii + 1 + m_perm[jj + 1 + m_perm[kk + 1 + m_perm[ll + 1]]]], x4, y4, z4, w4);

        return static_cast<float>(Simplex4DNormalisation * sum);
    }

    Vec3 Noise::SimplexGradient(float x, float y, float z) const noexcept
    {
        return Vec3(SimplexGradient(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)));
    }

    Vec3D Noise::SimplexGradient(double x, double y, double z) const noexcept
    {
        constexpr double skew3D      = 1.0 / 3.0;
        constexpr double unskew3D    = 1.0 / 6.0;
        constexpr double twoUnskew   = 2.0 * unskew3D;
        constexpr double threeUnskew = 3.0 * unskew3D;

        const double s  = (x + y + z) * skew3D;
        const int64_t i = static_cast<int64_t>(std::floor(x + s));
        const int64_t j = static_cast<int64_t>(std::floor(y + s));
        const int64_t k = static_cast<int64_t>(std::floor(z + s));

        const double t  = static_cast<double>(i + j + k) * unskew3D;
        const double x0 = x - (static_cast<double>(i) - t);
        const double y0 = y - (static_cast<double>(j) - t);
        const double z0 = z - (static_cast<double>(k) - t);

        int32_t i1, j1, k1;
        int32_t i2, j2, k2;

        if (x0 >= y0)
        {
            if (y0 >= z0)      { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
            else if (x0 >= z0) { i1 = 1; j1 = 0; k1 = 0; i2 = 1; j2 = 0; k2 = 1; }
            else               { i1 = 0; j1 = 0; k1 = 1; i2 = 1; j2 = 0; k2 = 1; }
        }
        else
        {
            if (y0 < z0)       { i1 = 0; j1 = 0; k1 = 1; i2 = 0; j2 = 1; k2 = 1; }
            else if (x0 < z0)  { i1 = 0; j1 = 1; k1 = 0; i2 = 0; j2 = 1; k2 = 1; }
            else               { i1 = 0; j1 = 1; k1 = 0; i2 = 1; j2 = 1; k2 = 0; }
        }

        const double x1 = x0 - static_cast<double>(i1) + unskew3D;
        const double y1 = y0 - static_cast<double>(j1) + unskew3D;
        const double z1 = z0 - static_cast<double>(k1) + unskew3D;

        const double x2 = x0 - static_cast<double>(i2) + twoUnskew;
        const double y2 = y0 - static_cast<double>(j2) + twoUnskew;
        const double z2 = z0 - static_cast<double>(k2) + twoUnskew;

        const double x3 = x0 - 1.0 + threeUnskew;
        const double y3 = y0 - 1.0 + threeUnskew;
        const double z3 = z0 - 1.0 + threeUnskew;

        const int32_t ii = static_cast<int32_t>(i & PermTableMask);
        const int32_t jj = static_cast<int32_t>(j & PermTableMask);
        const int32_t kk = static_cast<int32_t>(k & PermTableMask);

        Vec3D totalDeriv = Vec3D::Zero();
        const auto accumulateDerivative = [&](uint8_t hash, double cx, double cy, double cz) noexcept
        {
            const double tCorner = SimplexKernelRadiusSq - cx * cx - cy * cy - cz * cz;
            if (tCorner > 0.0)
            {
                const double tSq   = tCorner * tCorner;
                const double tCu   = tSq * tCorner;
                const double tQu   = tSq * tSq;
                const Vec3D grad   = GradientVector3D(hash);
                const double gDotX = grad.x * cx + grad.y * cy + grad.z * cz;
                const double radialScale = KernelDerivativeMultiplier * tCu * gDotX;
                totalDeriv.x += tQu * grad.x - radialScale * cx;
                totalDeriv.y += tQu * grad.y - radialScale * cy;
                totalDeriv.z += tQu * grad.z - radialScale * cz;
            }
        };

        accumulateDerivative(m_perm[ii + m_perm[jj + m_perm[kk]]], x0, y0, z0);
        accumulateDerivative(m_perm[ii + i1 + m_perm[jj + j1 + m_perm[kk + k1]]], x1, y1, z1);
        accumulateDerivative(m_perm[ii + i2 + m_perm[jj + j2 + m_perm[kk + k2]]], x2, y2, z2);
        accumulateDerivative(m_perm[ii + 1 + m_perm[jj + 1 + m_perm[kk + 1]]], x3, y3, z3);

        return totalDeriv * Simplex3DNormalisation;
    }

    Vec4 Noise::SimplexGradient(float x, float y, float z, float w) const noexcept
    {
        return Vec4(SimplexGradient(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z), static_cast<double>(w)));
    }

    Vec4D Noise::SimplexGradient(double x, double y, double z, double w) const noexcept
    {
        constexpr double skew4D              = 0.309016994374947451;
        constexpr double unskew4D            = 0.138196601125010515;
        constexpr double twoUnskew           = 2.0 * unskew4D;
        constexpr double threeUnskew         = 3.0 * unskew4D;
        constexpr double fourUnskew          = 4.0 * unskew4D;
        constexpr int32_t rankFirstThreshold  = 3;
        constexpr int32_t rankSecondThreshold = 2;
        constexpr int32_t rankThirdThreshold  = 1;

        const double s  = (x + y + z + w) * skew4D;
        const int64_t i = static_cast<int64_t>(std::floor(x + s));
        const int64_t j = static_cast<int64_t>(std::floor(y + s));
        const int64_t k = static_cast<int64_t>(std::floor(z + s));
        const int64_t l = static_cast<int64_t>(std::floor(w + s));

        const double t  = static_cast<double>(i + j + k + l) * unskew4D;
        const double x0 = x - (static_cast<double>(i) - t);
        const double y0 = y - (static_cast<double>(j) - t);
        const double z0 = z - (static_cast<double>(k) - t);
        const double w0 = w - (static_cast<double>(l) - t);

        int32_t rankX = 0;
        int32_t rankY = 0;
        int32_t rankZ = 0;
        int32_t rankW = 0;

        if (x0 > y0) { ++rankX; } else { ++rankY; }
        if (x0 > z0) { ++rankX; } else { ++rankZ; }
        if (x0 > w0) { ++rankX; } else { ++rankW; }
        if (y0 > z0) { ++rankY; } else { ++rankZ; }
        if (y0 > w0) { ++rankY; } else { ++rankW; }
        if (z0 > w0) { ++rankZ; } else { ++rankW; }

        const int32_t i1 = (rankX >= rankFirstThreshold) ? 1 : 0;
        const int32_t j1 = (rankY >= rankFirstThreshold) ? 1 : 0;
        const int32_t k1 = (rankZ >= rankFirstThreshold) ? 1 : 0;
        const int32_t l1 = (rankW >= rankFirstThreshold) ? 1 : 0;

        const int32_t i2 = (rankX >= rankSecondThreshold) ? 1 : 0;
        const int32_t j2 = (rankY >= rankSecondThreshold) ? 1 : 0;
        const int32_t k2 = (rankZ >= rankSecondThreshold) ? 1 : 0;
        const int32_t l2 = (rankW >= rankSecondThreshold) ? 1 : 0;

        const int32_t i3 = (rankX >= rankThirdThreshold) ? 1 : 0;
        const int32_t j3 = (rankY >= rankThirdThreshold) ? 1 : 0;
        const int32_t k3 = (rankZ >= rankThirdThreshold) ? 1 : 0;
        const int32_t l3 = (rankW >= rankThirdThreshold) ? 1 : 0;

        const double x1 = x0 - static_cast<double>(i1) + unskew4D;
        const double y1 = y0 - static_cast<double>(j1) + unskew4D;
        const double z1 = z0 - static_cast<double>(k1) + unskew4D;
        const double w1 = w0 - static_cast<double>(l1) + unskew4D;

        const double x2 = x0 - static_cast<double>(i2) + twoUnskew;
        const double y2 = y0 - static_cast<double>(j2) + twoUnskew;
        const double z2 = z0 - static_cast<double>(k2) + twoUnskew;
        const double w2 = w0 - static_cast<double>(l2) + twoUnskew;

        const double x3 = x0 - static_cast<double>(i3) + threeUnskew;
        const double y3 = y0 - static_cast<double>(j3) + threeUnskew;
        const double z3 = z0 - static_cast<double>(k3) + threeUnskew;
        const double w3 = w0 - static_cast<double>(l3) + threeUnskew;

        const double x4 = x0 - 1.0 + fourUnskew;
        const double y4 = y0 - 1.0 + fourUnskew;
        const double z4 = z0 - 1.0 + fourUnskew;
        const double w4 = w0 - 1.0 + fourUnskew;

        const int32_t ii = static_cast<int32_t>(i & PermTableMask);
        const int32_t jj = static_cast<int32_t>(j & PermTableMask);
        const int32_t kk = static_cast<int32_t>(k & PermTableMask);
        const int32_t ll = static_cast<int32_t>(l & PermTableMask);

        Vec4D totalDeriv = Vec4D::Zero();
        const auto accumulateDerivative = [&](uint8_t hash, double cx, double cy, double cz, double cw) noexcept
        {
            const double tCorner = SimplexKernelRadiusSq - cx * cx - cy * cy - cz * cz - cw * cw;
            if (tCorner > 0.0)
            {
                const double tSq   = tCorner * tCorner;
                const double tCu   = tSq * tCorner;
                const double tQu   = tSq * tSq;
                const Vec4D grad   = GradientVector4D(hash);
                const double gDotX = grad.x * cx + grad.y * cy + grad.z * cz + grad.w * cw;
                const double radialScale = KernelDerivativeMultiplier * tCu * gDotX;
                totalDeriv.x += tQu * grad.x - radialScale * cx;
                totalDeriv.y += tQu * grad.y - radialScale * cy;
                totalDeriv.z += tQu * grad.z - radialScale * cz;
                totalDeriv.w += tQu * grad.w - radialScale * cw;
            }
        };

        accumulateDerivative(m_perm[ii + m_perm[jj + m_perm[kk + m_perm[ll]]]], x0, y0, z0, w0);
        accumulateDerivative(m_perm[ii + i1 + m_perm[jj + j1 + m_perm[kk + k1 + m_perm[ll + l1]]]], x1, y1, z1, w1);
        accumulateDerivative(m_perm[ii + i2 + m_perm[jj + j2 + m_perm[kk + k2 + m_perm[ll + l2]]]], x2, y2, z2, w2);
        accumulateDerivative(m_perm[ii + i3 + m_perm[jj + j3 + m_perm[kk + k3 + m_perm[ll + l3]]]], x3, y3, z3, w3);
        accumulateDerivative(m_perm[ii + 1 + m_perm[jj + 1 + m_perm[kk + 1 + m_perm[ll + 1]]]], x4, y4, z4, w4);

        return totalDeriv * Simplex4DNormalisation;
    }

    Vec3 Noise::Curl(float x, float y, float z) const noexcept
    {
        return Vec3(Curl(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z)));
    }

    Vec3D Noise::Curl(double x, double y, double z) const noexcept
    {
        // Closed-form analytical curl of three decorrelated 3D Simplex vector potential components (4x faster and free of finite-difference noise)
        const Vec3D gradPsiX = SimplexGradient(x, y, z);
        const Vec3D gradPsiY = SimplexGradient(x + CurlOffsetYx, y + CurlOffsetYy, z + CurlOffsetYz);
        const Vec3D gradPsiZ = SimplexGradient(x + CurlOffsetZx, y + CurlOffsetZy, z + CurlOffsetZz);

        return Vec3D(
            gradPsiZ.y - gradPsiY.z,
            gradPsiX.z - gradPsiZ.x,
            gradPsiY.x - gradPsiX.y
        );
    }

    Vec3 Noise::Curl(float x, float y, float z, float w) const noexcept
    {
        return Vec3(Curl(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z), static_cast<double>(w)));
    }

    Vec3D Noise::Curl(double x, double y, double z, double w) const noexcept
    {
        // Closed-form analytical spatial curl of three decorrelated 4D Simplex vector potential components
        const Vec4D gradPsiX = SimplexGradient(x, y, z, w);
        const Vec4D gradPsiY = SimplexGradient(x + CurlOffsetYx, y + CurlOffsetYy, z + CurlOffsetYz, w);
        const Vec4D gradPsiZ = SimplexGradient(x + CurlOffsetZx, y + CurlOffsetZy, z + CurlOffsetZz, w);

        return Vec3D(
            gradPsiZ.y - gradPsiY.z,
            gradPsiX.z - gradPsiZ.x,
            gradPsiY.x - gradPsiX.y
        );
    }

    // Worley / cellular noise implementation

    Vec2 Noise::WorleyF1F2(float x, float y) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));

        float f1Sq = 1e18f;
        float f2Sq = 1e18f;

        // Examine 3x3 surrounding neighbourhood cells
        for (int32_t dy = -1; dy <= 1; ++dy)
        {
            for (int32_t dx = -1; dx <= 1; ++dx)
            {
                const int32_t cx = xi + dx;
                const int32_t cy = yi + dy;

                const uint32_t hX = HashCoords(cx, cy);
                const uint32_t hY = HashCoords(cx + 41, cy + 97);

                const float px = static_cast<float>(cx) + HashToFloat(hX);
                const float py = static_cast<float>(cy) + HashToFloat(hY);

                const float diffX = px - x;
                const float diffY = py - y;
                const float distSq = diffX * diffX + diffY * diffY;

                if (distSq < f1Sq)
                {
                    f2Sq = f1Sq;
                    f1Sq = distSq;
                }
                else if (distSq < f2Sq)
                {
                    f2Sq = distSq;
                }
            }
        }

        return Vec2(std::sqrt(f1Sq), std::sqrt(f2Sq));
    }

    Vec2 Noise::WorleyF1F2(double x, double y) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));

        float f1Sq = 1e18f;
        float f2Sq = 1e18f;

        // Examine 3x3 surrounding neighbourhood cells
        for (int32_t dy = -1; dy <= 1; ++dy)
        {
            for (int32_t dx = -1; dx <= 1; ++dx)
            {
                const int64_t cx = xi + dx;
                const int64_t cy = yi + dy;

                const uint32_t hX = HashCoords(cx, cy);
                const uint32_t hY = HashCoords(cx + 41, cy + 97);

                const double px = static_cast<double>(cx) + static_cast<double>(HashToFloat(hX));
                const double py = static_cast<double>(cy) + static_cast<double>(HashToFloat(hY));

                const float diffX = static_cast<float>(px - x);
                const float diffY = static_cast<float>(py - y);
                const float distSq = diffX * diffX + diffY * diffY;

                if (distSq < f1Sq)
                {
                    f2Sq = f1Sq;
                    f1Sq = distSq;
                }
                else if (distSq < f2Sq)
                {
                    f2Sq = distSq;
                }
            }
        }

        return Vec2(std::sqrt(f1Sq), std::sqrt(f2Sq));
    }

    float Noise::Worley(float x, float y) const noexcept
    {
        return WorleyF1F2(x, y).x;
    }

    float Noise::Worley(double x, double y) const noexcept
    {
        return WorleyF1F2(x, y).x;
    }

    Vec2 Noise::WorleyF1F2(float x, float y, float z) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));
        const int32_t zi = static_cast<int32_t>(std::floor(z));

        float f1Sq = 1e18f;
        float f2Sq = 1e18f;

        // Examine 3x3x3 surrounding neighbourhood cells
        for (int32_t dz = -1; dz <= 1; ++dz)
        {
            for (int32_t dy = -1; dy <= 1; ++dy)
            {
                for (int32_t dx = -1; dx <= 1; ++dx)
                {
                    const int32_t cx = xi + dx;
                    const int32_t cy = yi + dy;
                    const int32_t cz = zi + dz;

                    const uint32_t hX = HashCoords(cx, cy, cz);
                    const uint32_t hY = HashCoords(cx + 37, cy + 73, cz + 109);
                    const uint32_t hZ = HashCoords(cx + 61, cy + 127, cz + 179);

                    const float px = static_cast<float>(cx) + HashToFloat(hX);
                    const float py = static_cast<float>(cy) + HashToFloat(hY);
                    const float pz = static_cast<float>(cz) + HashToFloat(hZ);

                    const float diffX = px - x;
                    const float diffY = py - y;
                    const float diffZ = pz - z;
                    const float distSq = diffX * diffX + diffY * diffY + diffZ * diffZ;

                    if (distSq < f1Sq)
                    {
                        f2Sq = f1Sq;
                        f1Sq = distSq;
                    }
                    else if (distSq < f2Sq)
                    {
                        f2Sq = distSq;
                    }
                }
            }
        }

        return Vec2(std::sqrt(f1Sq), std::sqrt(f2Sq));
    }

    Vec2 Noise::WorleyF1F2(double x, double y, double z) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));
        const int64_t zi = static_cast<int64_t>(std::floor(z));

        float f1Sq = 1e18f;
        float f2Sq = 1e18f;

        // Examine 3x3x3 surrounding neighbourhood cells
        for (int32_t dz = -1; dz <= 1; ++dz)
        {
            for (int32_t dy = -1; dy <= 1; ++dy)
            {
                for (int32_t dx = -1; dx <= 1; ++dx)
                {
                    const int64_t cx = xi + dx;
                    const int64_t cy = yi + dy;
                    const int64_t cz = zi + dz;

                    const uint32_t hX = HashCoords(cx, cy, cz);
                    const uint32_t hY = HashCoords(cx + 37, cy + 73, cz + 109);
                    const uint32_t hZ = HashCoords(cx + 61, cy + 127, cz + 179);

                    const double px = static_cast<double>(cx) + static_cast<double>(HashToFloat(hX));
                    const double py = static_cast<double>(cy) + static_cast<double>(HashToFloat(hY));
                    const double pz = static_cast<double>(cz) + static_cast<double>(HashToFloat(hZ));

                    const float diffX = static_cast<float>(px - x);
                    const float diffY = static_cast<float>(py - y);
                    const float diffZ = static_cast<float>(pz - z);
                    const float distSq = diffX * diffX + diffY * diffY + diffZ * diffZ;

                    if (distSq < f1Sq)
                    {
                        f2Sq = f1Sq;
                        f1Sq = distSq;
                    }
                    else if (distSq < f2Sq)
                    {
                        f2Sq = distSq;
                    }
                }
            }
        }

        return Vec2(std::sqrt(f1Sq), std::sqrt(f2Sq));
    }

    float Noise::Worley(float x, float y, float z) const noexcept
    {
        return WorleyF1F2(x, y, z).x;
    }

    float Noise::Worley(double x, double y, double z) const noexcept
    {
        return WorleyF1F2(x, y, z).x;
    }

    // Value lattice noise implementation

    float Noise::Value(float x, float y) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));
        const float xf = x - static_cast<float>(xi);
        const float yf = y - static_cast<float>(yi);

        const float u = Fade(xf);
        const float v = Fade(yf);

        const float v00 = HashToFloat(HashCoords(xi, yi)) * 2.0f - 1.0f;
        const float v10 = HashToFloat(HashCoords(xi + 1, yi)) * 2.0f - 1.0f;
        const float v01 = HashToFloat(HashCoords(xi, yi + 1)) * 2.0f - 1.0f;
        const float v11 = HashToFloat(HashCoords(xi + 1, yi + 1)) * 2.0f - 1.0f;

        const float x1 = Lerp(v00, v10, u);
        const float x2 = Lerp(v01, v11, u);

        return Lerp(x1, x2, v);
    }

    float Noise::Value(double x, double y) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));
        const float xf = static_cast<float>(x - static_cast<double>(xi));
        const float yf = static_cast<float>(y - static_cast<double>(yi));

        const float u = Fade(xf);
        const float v = Fade(yf);

        const float v00 = HashToFloat(HashCoords(xi,     yi    )) * 2.0f - 1.0f;
        const float v10 = HashToFloat(HashCoords(xi + 1, yi    )) * 2.0f - 1.0f;
        const float v01 = HashToFloat(HashCoords(xi,     yi + 1)) * 2.0f - 1.0f;
        const float v11 = HashToFloat(HashCoords(xi + 1, yi + 1)) * 2.0f - 1.0f;

        const float x1 = Lerp(v00, v10, u);
        const float x2 = Lerp(v01, v11, u);

        return Lerp(x1, x2, v);
    }

    float Noise::Value(float x, float y, float z) const noexcept
    {
        const int32_t xi = static_cast<int32_t>(std::floor(x));
        const int32_t yi = static_cast<int32_t>(std::floor(y));
        const int32_t zi = static_cast<int32_t>(std::floor(z));

        const float xf = x - static_cast<float>(xi);
        const float yf = y - static_cast<float>(yi);
        const float zf = z - static_cast<float>(zi);

        const float u = Fade(xf);
        const float v = Fade(yf);
        const float w = Fade(zf);

        const float v000 = HashToFloat(HashCoords(xi,     yi,     zi    )) * 2.0f - 1.0f;
        const float v100 = HashToFloat(HashCoords(xi + 1, yi,     zi    )) * 2.0f - 1.0f;
        const float v010 = HashToFloat(HashCoords(xi,     yi + 1, zi    )) * 2.0f - 1.0f;
        const float v110 = HashToFloat(HashCoords(xi + 1, yi + 1, zi    )) * 2.0f - 1.0f;
        const float v001 = HashToFloat(HashCoords(xi,     yi,     zi + 1)) * 2.0f - 1.0f;
        const float v101 = HashToFloat(HashCoords(xi + 1, yi,     zi + 1)) * 2.0f - 1.0f;
        const float v011 = HashToFloat(HashCoords(xi,     yi + 1, zi + 1)) * 2.0f - 1.0f;
        const float v111 = HashToFloat(HashCoords(xi + 1, yi + 1, zi + 1)) * 2.0f - 1.0f;

        const float x1 = Lerp(v000, v100, u);
        const float x2 = Lerp(v010, v110, u);
        const float y1 = Lerp(x1, x2, v);

        const float x3 = Lerp(v001, v101, u);
        const float x4 = Lerp(v011, v111, u);
        const float y2 = Lerp(x3, x4, v);

        return Lerp(y1, y2, w);
    }

    float Noise::Value(double x, double y, double z) const noexcept
    {
        const int64_t xi = static_cast<int64_t>(std::floor(x));
        const int64_t yi = static_cast<int64_t>(std::floor(y));
        const int64_t zi = static_cast<int64_t>(std::floor(z));

        const float xf = static_cast<float>(x - static_cast<double>(xi));
        const float yf = static_cast<float>(y - static_cast<double>(yi));
        const float zf = static_cast<float>(z - static_cast<double>(zi));

        const float u = Fade(xf);
        const float v = Fade(yf);
        const float w = Fade(zf);

        const float v000 = HashToFloat(HashCoords(xi,     yi,     zi    )) * 2.0f - 1.0f;
        const float v100 = HashToFloat(HashCoords(xi + 1, yi,     zi    )) * 2.0f - 1.0f;
        const float v010 = HashToFloat(HashCoords(xi,     yi + 1, zi    )) * 2.0f - 1.0f;
        const float v110 = HashToFloat(HashCoords(xi + 1, yi + 1, zi    )) * 2.0f - 1.0f;
        const float v001 = HashToFloat(HashCoords(xi,     yi,     zi + 1)) * 2.0f - 1.0f;
        const float v101 = HashToFloat(HashCoords(xi + 1, yi,     zi + 1)) * 2.0f - 1.0f;
        const float v011 = HashToFloat(HashCoords(xi,     yi + 1, zi + 1)) * 2.0f - 1.0f;
        const float v111 = HashToFloat(HashCoords(xi + 1, yi + 1, zi + 1)) * 2.0f - 1.0f;

        const float x1 = Lerp(v000, v100, u);
        const float x2 = Lerp(v010, v110, u);
        const float y1 = Lerp(x1, x2, v);

        const float x3 = Lerp(v001, v101, u);
        const float x4 = Lerp(v011, v111, u);
        const float y2 = Lerp(x3, x4, v);

        return Lerp(y1, y2, w);
    }

    // Fractal and spectral noise synthesisers implementation

    float Noise::FBM(float x, float y, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += Perlin(x * frequency, y * frequency) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::FBM(double x, double y, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        double frequency = 1.0;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += Perlin(x * frequency, y * frequency) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= static_cast<double>(lacunarity);
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::FBM(float x, float y, float z, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += Perlin(x * frequency, y * frequency, z * frequency) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::FBM(double x, double y, double z, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        double frequency = 1.0;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += Perlin(x * frequency, y * frequency, z * frequency) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= static_cast<double>(lacunarity);
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::Turbulence(float x, float y, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += std::abs(Perlin(x * frequency, y * frequency)) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::Turbulence(float x, float y, float z, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            value += std::abs(Perlin(x * frequency, y * frequency, z * frequency)) * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::RidgedMulti(float x, float y, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float weight    = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            float signal = 1.0f - std::abs(Perlin(x * frequency, y * frequency));
            signal *= signal;
            signal *= weight;
            weight = Clamp(signal * 2.0f, 0.0f, 1.0f);

            value += signal * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }

    float Noise::RidgedMulti(float x, float y, float z, int octaves, float persistence, float lacunarity) const noexcept
    {
        float value     = 0.0f;
        float amplitude = 1.0f;
        float frequency = 1.0f;
        float weight    = 1.0f;
        float maxAmp    = 0.0f;

        for (int i = 0; i < octaves; ++i)
        {
            float signal = 1.0f - std::abs(Perlin(x * frequency, y * frequency, z * frequency));
            signal *= signal;
            signal *= weight;
            weight = Clamp(signal * 2.0f, 0.0f, 1.0f);

            value += signal * amplitude;
            maxAmp += amplitude;
            amplitude *= persistence;
            frequency *= lacunarity;
        }

        return (maxAmp > 0.0f) ? (value / maxAmp) : 0.0f;
    }
}

