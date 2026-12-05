// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Star.h"
#include "Maths/PhysicalConstants.h"

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr double MinDirectionDistanceMetres = 1.0;
    }

    Star::Star(std::string_view name)
        : CelestialBody(name)
    {
        InitialiseSolarDefaults();
    }

    Star::Star(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : CelestialBody(meshHandle, name)
    {
        InitialiseSolarDefaults();
    }

    Star::Star(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : CelestialBody(meshHandle, materialHandle, name)
    {
        InitialiseSolarDefaults();
    }

    Star::Star(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : CelestialBody(std::move(mesh), name)
    {
        InitialiseSolarDefaults();
    }

    Star::Star(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : CelestialBody(std::move(mesh), std::move(material), name)
    {
        InitialiseSolarDefaults();
    }

    std::shared_ptr<Star> Star::CreateSol(std::string_view name)
    {
        return std::make_shared<Star>(name);
    }

    void Star::SetLuminosity(double luminosityWatts) noexcept
    {
        m_luminosityWatts = std::max(0.0, luminosityWatts);
    }

    void Star::SetLuminosityInSolarUnits(double solarLuminosities) noexcept
    {
        SetLuminosity(solarLuminosities * Maths::PhysicalConstants::SolarLuminosity);
    }

    double Star::GetLuminosityInSolarUnits() const noexcept
    {
        return m_luminosityWatts / Maths::PhysicalConstants::SolarLuminosity;
    }

    void Star::SetEffectiveTemperature(double temperatureKelvin) noexcept
    {
        m_effectiveTemperatureKelvin = std::clamp(
            temperatureKelvin,
            MinEffectiveTemperatureKelvin,
            MaxEffectiveTemperatureKelvin
        );
        RefreshChromaticityColour();

        if (const auto sunLight = m_sunLight.lock())
        {
            sunLight->SetColourTemperature(static_cast<float>(m_effectiveTemperatureKelvin));
        }
    }

    void Star::RecomputeLuminosityFromStefanBoltzmann() noexcept
    {
        const double radius = GetMeanRadius();
        const double temp2  = m_effectiveTemperatureKelvin * m_effectiveTemperatureKelvin;
        const double temp4  = temp2 * temp2;
        const double area   = 4.0 * Maths::Pi<double> * radius * radius;
        m_luminosityWatts   = area * Maths::PhysicalConstants::StefanBoltzmannConstant * temp4;
    }

    double Star::GetSurfaceRadiantExitance() const noexcept
    {
        const double radius = GetMeanRadius();
        if (radius <= 0.0 || m_luminosityWatts <= 0.0)
        {
            return 0.0;
        }
        const double area = 4.0 * Maths::Pi<double> * radius * radius;
        return m_luminosityWatts / area;
    }

    double Star::GetPeakWavelengthMetres() const noexcept
    {
        if (m_effectiveTemperatureKelvin <= 0.0)
        {
            return 0.0;
        }
        return Maths::PhysicalConstants::WienDisplacementConstant / m_effectiveTemperatureKelvin;
    }

    double Star::EvaluateIrradianceAtDistance(double distanceMetres) const noexcept
    {
        if (m_luminosityWatts <= 0.0)
        {
            return 0.0;
        }

        const double clampedDistance = std::max(distanceMetres, GetMeanRadius());
        if (clampedDistance <= 0.0)
        {
            return 0.0;
        }

        const double sphereArea = 4.0 * Maths::Pi<double> * clampedDistance * clampedDistance;
        return m_luminosityWatts / sphereArea;
    }

    double Star::EvaluateIrradianceAtPoint(const Maths::Vec3D& worldPoint) const noexcept
    {
        const double distanceMetres = (worldPoint - GetPosition()).Length();
        return EvaluateIrradianceAtDistance(distanceMetres);
    }

    double Star::EvaluateNormalizedSolarIrradianceAtPoint(const Maths::Vec3D& worldPoint) const noexcept
    {
        return EvaluateIrradianceAtPoint(worldPoint) / Maths::PhysicalConstants::TotalSolarIrradianceAt1Au;
    }

    double Star::EvaluateAngularRadiusAtDistance(double distanceMetres) const noexcept
    {
        const double radius = GetMeanRadius();
        if (distanceMetres <= radius || radius <= 0.0)
        {
            return (radius > 0.0) ? Maths::HalfPi<double> : 0.0;
        }

        const double sinHalfAngle = std::clamp(radius / distanceMetres, 0.0, 1.0);
        return std::asin(sinHalfAngle);
    }

    double Star::EvaluateAngularDiameterAtDistance(double distanceMetres) const noexcept
    {
        return 2.0 * EvaluateAngularRadiusAtDistance(distanceMetres);
    }

    Maths::Vec3D Star::EvaluateDirectionToStar(const Maths::Vec3D& observerWorldPoint) const noexcept
    {
        const Maths::Vec3D toStar = GetPosition() - observerWorldPoint;
        if (toStar.LengthSquared() <= MinDirectionDistanceMetres * MinDirectionDistanceMetres)
        {
            return Maths::Vec3D::Up();
        }
        return toStar.Normalised();
    }

    Renderer::StellarPhotometry Star::EvaluatePhotometry(const Maths::Vec3D& observerWorldPoint) const noexcept
    {
        const Maths::Vec3D toStar               = GetPosition() - observerWorldPoint;
        const double       distanceMetres       = toStar.Length();
        const double       clampedDistance      = std::max(distanceMetres, GetMeanRadius());
        const double       irradianceWm2        = EvaluateIrradianceAtDistance(distanceMetres);
        const double       normalizedIrradiance = irradianceWm2 / Maths::PhysicalConstants::TotalSolarIrradianceAt1Au;
        const double       angularRadiusRad     = EvaluateAngularRadiusAtDistance(distanceMetres);
        const double       distanceAu           = Maths::PhysicalConstants::MetresToAu(clampedDistance);
        const Maths::Vec3D unitToStar           = EvaluateDirectionToStar(observerWorldPoint);

        Renderer::StellarPhotometry photometry{};
        photometry.directionToStar = Maths::Vec3(
            static_cast<float>(unitToStar.x),
            static_cast<float>(unitToStar.y),
            static_cast<float>(unitToStar.z)
        );
        photometry.irradianceWm2        = static_cast<float>(irradianceWm2);
        photometry.normalizedIrradiance = static_cast<float>(normalizedIrradiance);
        photometry.angularRadiusRad     = static_cast<float>(angularRadiusRad);
        photometry.distanceAu           = static_cast<float>(distanceAu);
        photometry.effectiveTemperatureK = static_cast<float>(m_effectiveTemperatureKelvin);
        photometry.chromaticityRgb      = Maths::Vec3(
            m_chromaticityColour.x,
            m_chromaticityColour.y,
            m_chromaticityColour.z
        );
        photometry.hasActiveStar        = IsActive() && IsVisible() && (m_luminosityWatts > 0.0);

        return photometry;
    }

    void Star::SetSunLight(std::shared_ptr<Light> sunLight) noexcept
    {
        m_sunLight = sunLight;
        if (sunLight)
        {
            sunLight->SetColourTemperature(static_cast<float>(m_effectiveTemperatureKelvin));
        }
    }

    void Star::SynchroniseSunLight(const Maths::Vec3D& observerWorldPosition) noexcept
    {
        const auto sunLight = m_sunLight.lock();
        if (!sunLight)
        {
            return;
        }

        sunLight->SetColourTemperature(static_cast<float>(m_effectiveTemperatureKelvin));

        const Maths::Vec3D starToObserver = observerWorldPosition - GetPosition();
        if (starToObserver.LengthSquared() > MinDirectionDistanceMetres * MinDirectionDistanceMetres)
        {
            const Maths::Vec3D unitLightRay = starToObserver.Normalised();
            sunLight->SetDirection(Maths::Vec3(
                static_cast<float>(unitLightRay.x),
                static_cast<float>(unitLightRay.y),
                static_cast<float>(unitLightRay.z)
            ));
        }
    }

    void Star::InitialiseSolarDefaults() noexcept
    {
        using namespace Maths::PhysicalConstants;

        SetGravitationalParameter(SolarMu);
        SetMeanRadius(SolarRadius);
        SetAxialTilt(SolarAxialTilt);
        SetSiderealRotationPeriod(SolarSiderealRotationPeriod);
        m_luminosityWatts            = SolarLuminosity;
        m_effectiveTemperatureKelvin = SolarEffectiveTemperature;
        RefreshChromaticityColour();
    }

    void Star::RefreshChromaticityColour() noexcept
    {
        m_chromaticityColour = Light::ColourFromTemperature(static_cast<float>(m_effectiveTemperatureKelvin));
    }
}
