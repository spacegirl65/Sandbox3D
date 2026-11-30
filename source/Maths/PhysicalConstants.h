// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "MathsCommon.h"

namespace Sandbox3D::Maths::PhysicalConstants
{
    // Universal physical constants in SI base units (CODATA 2018 / SI 2019 exact definitions)
    inline constexpr double SpeedOfLight            = 299792458.0;          // Exact speed of light in vacuum (m/s)
    inline constexpr double GravitationalConstant   = 6.67430e-11;          // Newtonian constant of gravitation G (m^3 / (kg * s^2))
    inline constexpr double PlanckConstant          = 6.62607015e-34;       // Exact Planck constant h (J * s)
    inline constexpr double BoltzmannConstant       = 1.380649e-23;         // Exact Boltzmann constant k_B (J / K)
    inline constexpr double StefanBoltzmannConstant = 5.670374419e-8;       // Stefan-Boltzmann radiative constant sigma (W / (m^2 * K^4))
    inline constexpr double WienDisplacementConstant = 2.897771955e-3;      // Wien wavelength displacement constant b (m * K)
    inline constexpr double StandardEarthGravity    = 9.80665;              // Exact CGPM standard gravitational acceleration g_0 (m/s^2)

    // Astronomical distance and time scales in SI base units (IAU 2012 / 2015 Resolutions)
    inline constexpr double AstronomicalUnit        = 149597870700.0;       // Exact IAU astronomical unit (m)
    inline constexpr double JulianDaySeconds        = 86400.0;              // Exact IAU Julian day duration (s)
    inline constexpr double JulianYearDays          = 365.25;               // Exact Julian year length in Julian days
    inline constexpr double JulianYearSeconds       = JulianYearDays * JulianDaySeconds; // Exact Julian year duration (31,557,600 s)
    inline constexpr double LightYear               = SpeedOfLight * JulianYearSeconds;  // Exact IAU Julian light-year (m)
    inline constexpr double ArcsecondsPerRadian     = 648000.0 / Pi<double>;
    inline constexpr double Parsec                  = ArcsecondsPerRadian * AstronomicalUnit; // Exact IAU parsec definition (m)

    // Solar nominal reference parameters (IAU 2015 Resolution B3 and JPL DE440)
    inline constexpr double SolarMu                     = 1.3271244004193938e20; // Heliocentric gravitational parameter GM_Sun (m^3/s^2)
    inline constexpr double SolarMass                   = SolarMu / GravitationalConstant; // Solar mass M_Sun (kg)
    inline constexpr double SolarRadius                 = 6.957e8;               // Nominal IAU solar photospheric radius R_Sun (m)
    inline constexpr double SolarLuminosity             = 3.828e26;              // Nominal IAU bolometric solar luminosity L_Sun (W)
    inline constexpr double SolarEffectiveTemperature   = 5772.0;                // Nominal IAU solar effective temperature T_eff (K)
    inline constexpr double TotalSolarIrradianceAt1Au   = 1361.0;                // Nominal total solar irradiance at 1 AU (W/m^2)
    inline constexpr double SolarSiderealRotationPeriod = 2192832.0;             // Carrington sidereal rotation period (25.38 d in s)
    inline constexpr double SolarAxialTilt              = 7.25 * DegToRad<double>; // Solar equatorial inclination to the ecliptic (rad)

    // Earth reference parameters for validation benchmarks and comparative planetary scaling (IAU / WGS84)
    inline constexpr double EarthMu         = 3.986004418e14;               // Geocentric gravitational parameter GM_Earth (m^3/s^2)
    inline constexpr double EarthMass       = EarthMu / GravitationalConstant; // Earth mass M_Earth (kg)
    inline constexpr double EarthMeanRadius = 6.3710088e6;                  // Volumetric mean radius of Earth (m)

    // 1 Ceres physical and J2000 ecliptic orbital reference parameters (NASA Dawn Mission & JPL Horizons)
    inline constexpr double CeresMu                       = 6.26325e10;     // Ceres gravitational parameter GM_Ceres from Dawn gravity science (m^3/s^2)
    inline constexpr double CeresMass                     = CeresMu / GravitationalConstant; // Ceres mass (~9.384e20 kg)
    inline constexpr double CeresMeanRadius               = 469730.0;       // Volumetric mean radius of Ceres (m)
    inline constexpr double CeresEquatorialRadius         = 482600.0;       // Mean equatorial radius of Ceres (m)
    inline constexpr double CeresPolarRadius              = 445900.0;       // Polar radius of Ceres (m)
    inline constexpr double CeresSurfaceGravity           = 0.284;          // Mean equatorial/surface gravity of Ceres (m/s^2)
    inline constexpr double CeresSiderealRotationPeriod   = 32667.012;      // Dawn sidereal rotation period (9.07417 h in s)
    inline constexpr double CeresAxialTilt                = 4.03 * DegToRad<double>; // Ceres spin-axis obliquity relative to orbital plane (rad)
    inline constexpr double CeresGeometricAlbedo          = 0.090;          // Global V-band geometric albedo
    inline constexpr double CeresSemiMajorAxis            = 2.7675059 * AstronomicalUnit; // J2000 heliocentric semi-major axis a (m)
    inline constexpr double CeresEccentricity             = 0.075823;       // J2000 orbital eccentricity e
    inline constexpr double CeresInclination              = 10.5934 * DegToRad<double>; // J2000 ecliptic inclination i (rad)
    inline constexpr double CeresLongitudeOfAscendingNode = 80.3055 * DegToRad<double>; // J2000 longitude of ascending node Omega (rad)
    inline constexpr double CeresArgumentOfPeriapsis      = 73.5977 * DegToRad<double>; // J2000 argument of periapsis omega (rad)
    inline constexpr double CeresMeanAnomalyAtJ2000       = 95.9892 * DegToRad<double>; // J2000 mean anomaly at epoch M_0 (rad)

    // Astronomical unit and gravitational parameter conversion utilities
    [[nodiscard]] constexpr double AuToMetres(double astronomicalUnits) noexcept
    {
        return astronomicalUnits * AstronomicalUnit;
    }

    [[nodiscard]] constexpr double MetresToAu(double metres) noexcept
    {
        return metres / AstronomicalUnit;
    }

    [[nodiscard]] constexpr double GravitationalParameterFromMass(double massKg) noexcept
    {
        return GravitationalConstant * massKg;
    }

    [[nodiscard]] constexpr double MassFromGravitationalParameter(double mu) noexcept
    {
        return mu / GravitationalConstant;
    }
}
