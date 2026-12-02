// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Planetoid.h"
#include "Maths/PhysicalConstants.h"

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr double MinDirectionLenSq = 1e-18;

        [[nodiscard]] Maths::QuatD ExtractPureWorldRotation(const Maths::Mat4x4D& worldMatrix) noexcept
        {
            constexpr double minAxisLen = 1e-6;
            const Maths::Vec3D r0(worldMatrix.m[0][0], worldMatrix.m[0][1], worldMatrix.m[0][2]);
            const Maths::Vec3D r1(worldMatrix.m[1][0], worldMatrix.m[1][1], worldMatrix.m[1][2]);
            const Maths::Vec3D r2(worldMatrix.m[2][0], worldMatrix.m[2][1], worldMatrix.m[2][2]);

            const Maths::Vec3D u0 = r0 / std::max(r0.Length(), minAxisLen);
            const Maths::Vec3D u1 = r1 / std::max(r1.Length(), minAxisLen);
            const Maths::Vec3D u2 = r2 / std::max(r2.Length(), minAxisLen);

            const Maths::Mat3x3D pureRot(
                u0.x, u0.y, u0.z,
                u1.x, u1.y, u1.z,
                u2.x, u2.y, u2.z
            );
            return Maths::QuatD::FromRotationMatrix(pureRot).Normalised();
        }
    }

    Planetoid::Planetoid(std::string_view name)
        : CelestialBody(name)
    {
    }

    Planetoid::Planetoid(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : CelestialBody(meshHandle, name)
    {
    }

    Planetoid::Planetoid(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : CelestialBody(meshHandle, materialHandle, name)
    {
    }

    Planetoid::Planetoid(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : CelestialBody(std::move(mesh), name)
    {
    }

    Planetoid::Planetoid(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : CelestialBody(std::move(mesh), std::move(material), name)
    {
    }

    std::shared_ptr<Planetoid> Planetoid::Create(const PlanetoidParameters& parameters)
    {
        auto planetoid = std::make_shared<Planetoid>(parameters.name);
        planetoid->SetGravitationalParameter(parameters.gravitationalParameter);
        planetoid->SetTriaxialRadii(parameters.triaxialRadii, parameters.meanRadius);
        planetoid->SetAxialTilt(parameters.axialTiltRadians);
        planetoid->SetSiderealRotationPeriod(parameters.siderealRotationPeriodSeconds);
        planetoid->SetPrimeMeridianAtEpoch(parameters.primeMeridianAtEpochRadians);
        planetoid->SetSurfaceSeed(parameters.surfaceSeed);
        planetoid->SetGeometricAlbedo(parameters.geometricAlbedo);
        planetoid->SetBondAlbedo(parameters.bondAlbedo);
        planetoid->SetSurfaceTintColour(parameters.surfaceTintColour);

        if (parameters.atmosphere.has_value())
        {
            planetoid->SetAtmosphere(*parameters.atmosphere);
        }
        else
        {
            planetoid->ClearAtmosphere();
        }

        if (parameters.orbitElements.has_value())
        {
            OrbitState orbit{};
            orbit.elements = *parameters.orbitElements;
            if (parameters.centralBody)
            {
                orbit.parentBodyId = parameters.centralBody->GetId();
                orbit.parentBody   = parameters.centralBody;
                if (orbit.elements.centralMu <= 0.0)
                {
                    orbit.elements.centralMu = parameters.centralBody->GetGravitationalParameter();
                }
            }
            planetoid->SetOrbitState(orbit);
        }

        return planetoid;
    }

    std::shared_ptr<Planetoid> Planetoid::Create(
        std::string_view name,
        double gravitationalParameter,
        const Maths::Vec3D& triaxialRadii,
        double meanRadius,
        double axialTiltRadians,
        double siderealRotationPeriodSeconds,
        double primeMeridianAtEpochRadians,
        uint64_t surfaceSeed,
        double geometricAlbedo,
        double bondAlbedo,
        const Maths::Vec3& surfaceTintColour,
        const std::optional<AtmosphereParameters>& atmosphere,
        const std::shared_ptr<CelestialBody>& centralBody,
        const std::optional<Maths::KeplerianOrbitD>& orbitElements
    )
    {
        return Create(PlanetoidParameters{
            .name                          = name,
            .gravitationalParameter        = gravitationalParameter,
            .triaxialRadii                 = triaxialRadii,
            .meanRadius                    = meanRadius,
            .axialTiltRadians              = axialTiltRadians,
            .siderealRotationPeriodSeconds = siderealRotationPeriodSeconds,
            .primeMeridianAtEpochRadians   = primeMeridianAtEpochRadians,
            .surfaceSeed                   = surfaceSeed,
            .geometricAlbedo               = geometricAlbedo,
            .bondAlbedo                    = bondAlbedo,
            .surfaceTintColour             = surfaceTintColour,
            .atmosphere                    = atmosphere,
            .centralBody                   = centralBody,
            .orbitElements                 = orbitElements
        });
    }

    void Planetoid::SetMeanRadius(double radiusMetres) noexcept
    {
        const double previousMean = GetMeanRadius();
        const double clamped      = std::max(MinPositiveRadiusMetres, radiusMetres);
        m_triaxialRadii           = Maths::Vec3D(clamped, clamped, clamped);
        CelestialBody::SetMeanRadius(clamped);
        SynchroniseAtmospherePlanetRadius(previousMean, GetMeanRadius());
    }

    void Planetoid::SetOblateRadii(double equatorialRadiusMetres, double polarRadiusMetres) noexcept
    {
        const double eq    = std::max(MinPositiveRadiusMetres, equatorialRadiusMetres);
        const double polar = std::max(MinPositiveRadiusMetres, polarRadiusMetres);
        const double volumetricMean = std::cbrt(eq * eq * polar);
        SetTriaxialRadii(Maths::Vec3D(eq, polar, eq), volumetricMean);
    }

    void Planetoid::SetTriaxialRadii(const Maths::Vec3D& radiiMetres, double explicitMeanRadiusMetres) noexcept
    {
        const double previousMean = GetMeanRadius();
        const double rx = std::max(MinPositiveRadiusMetres, radiiMetres.x);
        const double ry = std::max(MinPositiveRadiusMetres, radiiMetres.y);
        const double rz = std::max(MinPositiveRadiusMetres, radiiMetres.z);
        m_triaxialRadii = Maths::Vec3D(rx, ry, rz);

        const double resolvedMean = (explicitMeanRadiusMetres > 0.0)
            ? std::max(MinPositiveRadiusMetres, explicitMeanRadiusMetres)
            : std::cbrt(rx * ry * rz);

        CelestialBody::SetMeanRadius(resolvedMean);
        SynchroniseAtmospherePlanetRadius(previousMean, GetMeanRadius());
    }

    double Planetoid::GetEquatorialRadius() const noexcept
    {
        return 0.5 * (m_triaxialRadii.x + m_triaxialRadii.z);
    }

    double Planetoid::GetMaximumRadius() const noexcept
    {
        return std::max({ m_triaxialRadii.x, m_triaxialRadii.y, m_triaxialRadii.z, GetMeanRadius() });
    }

    double Planetoid::GetPolarFlattening() const noexcept
    {
        const double eq = GetEquatorialRadius();
        if (eq <= 0.0)
        {
            return 0.0;
        }
        return (eq - m_triaxialRadii.y) / eq;
    }

    double Planetoid::EvaluateEllipsoidRadiusInDirection(const Maths::Vec3D& localDirection) const noexcept
    {
        const double lenSq = localDirection.LengthSquared();
        if (lenSq <= MinDirectionLenSq)
        {
            return GetMeanRadius();
        }

        const Maths::Vec3D unitDir = localDirection / std::sqrt(lenSq);
        const double nx = unitDir.x / std::max(MinPositiveRadiusMetres, m_triaxialRadii.x);
        const double ny = unitDir.y / std::max(MinPositiveRadiusMetres, m_triaxialRadii.y);
        const double nz = unitDir.z / std::max(MinPositiveRadiusMetres, m_triaxialRadii.z);
        const double invRadiusSq = nx * nx + ny * ny + nz * nz;
        if (invRadiusSq <= 0.0)
        {
            return GetMeanRadius();
        }

        return 1.0 / std::sqrt(invRadiusSq);
    }

    double Planetoid::EvaluateSurfaceRadiusInDirection(const Maths::Vec3D& localDirection) const noexcept
    {
        const double lenSq = localDirection.LengthSquared();
        const Maths::Vec3D unitDir = (lenSq > MinDirectionLenSq)
            ? (localDirection / std::sqrt(lenSq))
            : Maths::Vec3D::Up();

        const double baseRadius = EvaluateEllipsoidRadiusInDirection(unitDir);
        const double elevation  = m_surface ? m_surface->SampleElevation(unitDir) : 0.0;
        return std::max(MinPositiveRadiusMetres, baseRadius + elevation);
    }

    double Planetoid::EvaluateAltitudeAboveSurface(const Maths::Vec3D& worldPoint) const noexcept
    {
        const Maths::Vec3D worldOffset = worldPoint - GetPosition();
        const double radialDistance    = worldOffset.Length();
        if (radialDistance <= MinPositiveRadiusMetres)
        {
            return -GetMeanRadius();
        }

        const Maths::QuatD invWorldRot = ExtractPureWorldRotation(m_worldMatrix).Conjugate();
        const Maths::Vec3D localOffset = invWorldRot.Rotate(worldOffset);
        return radialDistance - EvaluateSurfaceRadiusInDirection(localOffset);
    }

    Maths::Vec3D Planetoid::EvaluateGravitationalAccelerationAtPoint(const Maths::Vec3D& worldPoint) const noexcept
    {
        const double mu = GetGravitationalParameter();
        if (mu <= 0.0)
        {
            return Maths::Vec3D::Zero();
        }

        const Maths::Vec3D radialOffset = worldPoint - GetPosition();
        const double distSq             = radialOffset.LengthSquared();
        const double minCoreRadius      = std::max(MinPositiveRadiusMetres, 0.01 * GetMeanRadius());
        const double clampedDist        = std::max(std::sqrt(distSq), minCoreRadius);

        if (distSq <= MinDirectionLenSq)
        {
            return Maths::Vec3D::Zero();
        }

        const Maths::Vec3D outwardUnit = radialOffset / std::sqrt(distSq);
        const double accelMagnitude    = mu / (clampedDist * clampedDist);
        return -outwardUnit * accelMagnitude;
    }

    void Planetoid::SetGeometricAlbedo(double geometricAlbedo) noexcept
    {
        m_geometricAlbedo = std::clamp(geometricAlbedo, 0.0, 1.0);
    }

    void Planetoid::SetBondAlbedo(double bondAlbedo) noexcept
    {
        m_bondAlbedo = std::clamp(bondAlbedo, 0.0, 1.0);
    }

    void Planetoid::SetSurfaceTintColour(const Maths::Vec3& linearRgbTint) noexcept
    {
        m_surfaceTintColour = Maths::Vec3(
            std::max(0.0f, linearRgbTint.x),
            std::max(0.0f, linearRgbTint.y),
            std::max(0.0f, linearRgbTint.z)
        );
    }

    double Planetoid::EvaluateEquilibriumTemperature(double incidentIrradianceWm2) const noexcept
    {
        if (incidentIrradianceWm2 <= 0.0)
        {
            return 0.0;
        }

        const double absorbedFlux = (1.0 - m_bondAlbedo) * incidentIrradianceWm2 * 0.25;
        return std::pow(absorbedFlux / Maths::PhysicalConstants::StefanBoltzmannConstant, 0.25);
    }

    void Planetoid::SetAtmosphere(const AtmosphereParameters& parameters) noexcept
    {
        m_atmosphere = parameters;
        if (m_atmosphere->planetParams.x <= 0.0f)
        {
            m_atmosphere->planetParams.x = static_cast<float>(GetMeanRadius());
        }
    }

    void Planetoid::ClearAtmosphere() noexcept
    {
        m_atmosphere.reset();
    }

    double Planetoid::GetAtmosphereTopRadius() const noexcept
    {
        if (!m_atmosphere.has_value())
        {
            return GetMeanRadius();
        }
        return std::max(GetMeanRadius(), static_cast<double>(m_atmosphere->planetParams.y));
    }

    double Planetoid::GetAtmosphereThickness() const noexcept
    {
        if (!m_atmosphere.has_value())
        {
            return 0.0;
        }
        return std::max(0.0, GetAtmosphereTopRadius() - static_cast<double>(m_atmosphere->planetParams.x));
    }

    void Planetoid::SetSurface(std::shared_ptr<PlanetoidSurface> surface) noexcept
    {
        m_surface = std::move(surface);
    }

    void Planetoid::ClearSurface() noexcept
    {
        m_surface.reset();
    }

    bool Planetoid::IsRenderable() const noexcept
    {
        return (m_surface != nullptr) || CelestialBody::IsRenderable();
    }

    std::span<const Renderer::RenderItem> Planetoid::GetRenderItems() const noexcept
    {
        if (!m_isVisible)
        {
            return {};
        }

        if (m_surface)
        {
            m_surfaceRenderItems.clear();
            m_surface->CollectRenderItems(m_surfaceRenderItems);
            for (auto& item : m_surfaceRenderItems)
            {
                if (item.owner == nullptr)
                {
                    item.owner = this;
                }
            }
            if (!m_surfaceRenderItems.empty())
            {
                return m_surfaceRenderItems;
            }
        }

        return CelestialBody::GetRenderItems();
    }

    Maths::BoundingBoxD Planetoid::GetWorldBoundingBox() const noexcept
    {
        if (m_collider || HasMesh())
        {
            return CelestialBody::GetWorldBoundingBox();
        }

        const Maths::Vec3D centre = GetPosition();
        const double maxRadius    = GetMaximumRadius();
        const Maths::Vec3D extent(maxRadius, maxRadius, maxRadius);
        return Maths::BoundingBoxD(centre - extent, centre + extent);
    }

    Maths::BoundingSphereD Planetoid::GetWorldBoundingSphere() const noexcept
    {
        if (m_collider || HasMesh())
        {
            return CelestialBody::GetWorldBoundingSphere();
        }

        return Maths::BoundingSphereD(GetPosition(), GetMaximumRadius());
    }

    void Planetoid::SynchroniseAtmospherePlanetRadius(double previousMeanRadius, double newMeanRadius) noexcept
    {
        if (!m_atmosphere.has_value())
        {
            return;
        }

        const double prevBottom = (m_atmosphere->planetParams.x > 0.0f)
            ? static_cast<double>(m_atmosphere->planetParams.x)
            : previousMeanRadius;
        const double thickness  = std::max(0.0, static_cast<double>(m_atmosphere->planetParams.y) - prevBottom);
        m_atmosphere->planetParams.x = static_cast<float>(newMeanRadius);
        m_atmosphere->planetParams.y = static_cast<float>(newMeanRadius + thickness);
    }
}
