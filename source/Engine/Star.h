// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "CelestialBody.h"
#include "Light.h"

#include <memory>
#include <string_view>

namespace Sandbox3D::Engine
{
    // Represents the central solar star (Sol) of the Solar System / active scene
    // Encapsulates bolometric luminosity, photospheric effective temperature, Planckian chromaticity, and 1/r^2 irradiance
    class Star : public CelestialBody
    {
    public:
        static constexpr double MinEffectiveTemperatureKelvin = 1000.0;
        static constexpr double MaxEffectiveTemperatureKelvin = 40000.0;

        explicit Star(std::string_view name = "Sol");
        explicit Star(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "Sol");
        Star(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "Sol");
        explicit Star(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "Sol");
        Star(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "Sol");
        ~Star() override = default;

        Star(const Star&) = delete;
        Star& operator=(const Star&) = delete;
        Star(Star&&) noexcept = default;
        Star& operator=(Star&&) noexcept = default;

        // Factory helper constructing a nominal IAU 2015 G2V solar star (Sol)
        [[nodiscard]] static std::shared_ptr<Star> CreateSol(std::string_view name = "Sol");

        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "Star"; }

        // Bolometric luminosity L and photospheric effective temperature T_eff (SI units: W, K)
        void SetLuminosity(double luminosityWatts) noexcept;
        [[nodiscard]] double GetLuminosity() const noexcept { return m_luminosityWatts; }

        void SetLuminosityInSolarUnits(double solarLuminosities) noexcept;
        [[nodiscard]] double GetLuminosityInSolarUnits() const noexcept;

        void SetEffectiveTemperature(double temperatureKelvin) noexcept;
        [[nodiscard]] double GetEffectiveTemperature() const noexcept { return m_effectiveTemperatureKelvin; }

        // Recomputes bolometric luminosity from current mean radius and T_eff via L = 4 * pi * R^2 * sigma * T_eff^4
        void RecomputeLuminosityFromStefanBoltzmann() noexcept;

        // Photospheric radiant exitance M = L / (4 * pi * R^2) (W / m^2), Wien peak wavelength (m), and Planckian RGB tint
        [[nodiscard]] double GetSurfaceRadiantExitance() const noexcept;
        [[nodiscard]] double GetPeakWavelengthMetres() const noexcept;
        [[nodiscard]] const Maths::Vec4& GetChromaticityColour() const noexcept { return m_chromaticityColour; }

        // Heliocentric inverse-square irradiance E(r) = L / (4 * pi * r^2) (W / m^2) and apparent angular size (rad)
        [[nodiscard]] double EvaluateIrradianceAtDistance(double distanceMetres) const noexcept;
        [[nodiscard]] double EvaluateIrradianceAtPoint(const Maths::Vec3D& worldPoint) const noexcept;
        [[nodiscard]] double EvaluateNormalizedSolarIrradianceAtPoint(const Maths::Vec3D& worldPoint) const noexcept;

        [[nodiscard]] double EvaluateAngularRadiusAtDistance(double distanceMetres) const noexcept;
        [[nodiscard]] double EvaluateAngularDiameterAtDistance(double distanceMetres) const noexcept;
        [[nodiscard]] Maths::Vec3D EvaluateDirectionToStar(const Maths::Vec3D& observerWorldPoint) const noexcept;

        // Evaluates a renderer-agnostic stellar photometry descriptor for any observer world position in double precision
        [[nodiscard]] Renderer::StellarPhotometry EvaluatePhotometry(const Maths::Vec3D& observerWorldPoint) const noexcept;

        // Optional link to the active scene's primary directional sunlight
        void SetSunLight(std::shared_ptr<Light> sunLight) noexcept;
        [[nodiscard]] std::shared_ptr<Light> GetSunLight() const noexcept { return m_sunLight.lock(); }
        void SynchroniseSunLight(const Maths::Vec3D& observerWorldPosition) noexcept;

    private:
        void InitialiseSolarDefaults() noexcept;
        void RefreshChromaticityColour() noexcept;

    private:
        double               m_luminosityWatts{ Maths::PhysicalConstants::SolarLuminosity };
        double               m_effectiveTemperatureKelvin{ Maths::PhysicalConstants::SolarEffectiveTemperature };
        Maths::Vec4          m_chromaticityColour{ 1.0f, 1.0f, 1.0f, 1.0f };
        std::weak_ptr<Light> m_sunLight{};
    };
}
