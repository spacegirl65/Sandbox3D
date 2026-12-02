// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Body.h"

#include <limits>
#include <string_view>

namespace Sandbox3D::Engine
{
    // Base astronomical entity representing a self-gravitating body (star, planet, dwarf planet, moon, or asteroid)
    // Stores double-precision gravitational parameter (GM), radius, obliquity, sidereal spin, and Sphere of Influence (SOI)
    class CelestialBody : public Body
    {
    public:
        static constexpr double DefaultMeanRadiusMetres    = 1000.0;
        static constexpr double MinPositiveRadiusMetres    = 1e-3;
        static constexpr double MinRotationPeriodSeconds   = 1e-6;

        explicit CelestialBody(std::string_view name = "CelestialBody");
        explicit CelestialBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "CelestialBody");
        CelestialBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "CelestialBody");
        explicit CelestialBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "CelestialBody");
        CelestialBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "CelestialBody");
        ~CelestialBody() override = default;

        CelestialBody(const CelestialBody&) = delete;
        CelestialBody& operator=(const CelestialBody&) = delete;
        CelestialBody(CelestialBody&&) noexcept = default;
        CelestialBody& operator=(CelestialBody&&) noexcept = default;

        // Polymorphic simulation lifecycle overrides
        void Update(float deltaTime) override;
        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "CelestialBody"; }

        // Spatial transform overrides preserving local scale across sidereal spin updates
        void SetWorldMatrix(const Maths::Mat4x4D& worldMatrix) override;
        void SetLocalMatrix(const Maths::Mat4x4D& localMatrix) override;

        // Mass and standard gravitational parameter mu = G * M (SI units: kg, m^3 / s^2)
        void SetMass(double massKg) noexcept;
        [[nodiscard]] double GetMass() const noexcept { return m_mass; }

        void SetGravitationalParameter(double mu) noexcept;
        [[nodiscard]] double GetGravitationalParameter() const noexcept { return m_gravitationalParameter; }

        // Volumetric mean radius and derived surface gravity / escape speed (SI units: m, m / s^2, m / s)
        virtual void SetMeanRadius(double radiusMetres) noexcept;
        [[nodiscard]] double GetMeanRadius() const noexcept { return m_meanRadius; }

        [[nodiscard]] double GetSurfaceGravity() const noexcept;
        [[nodiscard]] double GetSurfaceEscapeSpeed() const noexcept;

        // Axial obliquity and sidereal spin state (SI units: rad, s, rad / s)
        void SetAxialTilt(double axialTiltRadians) noexcept;
        [[nodiscard]] double GetAxialTilt() const noexcept { return m_axialTiltRadians; }

        // Positive period denotes prograde rotation, negative denotes retrograde rotation, and zero disables spin
        void SetSiderealRotationPeriod(double periodSeconds) noexcept;
        [[nodiscard]] double GetSiderealRotationPeriod() const noexcept { return m_siderealRotationPeriodSeconds; }
        [[nodiscard]] double GetSiderealAngularSpeed() const noexcept;

        void SetPrimeMeridianAtEpoch(double angleRadians) noexcept;
        [[nodiscard]] double GetPrimeMeridianAtEpoch() const noexcept { return m_primeMeridianAtEpochRadians; }

        void SetRotationPhase(double angleRadians) noexcept;
        [[nodiscard]] double GetRotationPhase() const noexcept { return m_rotationPhaseRadians; }

        void SetAxialRotationEnabled(bool enabled) noexcept { m_axialRotationEnabled = enabled; }
        [[nodiscard]] bool IsAxialRotationEnabled() const noexcept { return m_axialRotationEnabled; }

        // Deterministically evaluates and applies sidereal rotation W(t) = W_0 + omega * t at a given epoch (s)
        void SetRotationAtEpoch(double epochSeconds) noexcept;

        [[nodiscard]] Maths::QuatD EvaluateLocalOrientation() const noexcept;
        [[nodiscard]] Maths::Vec3D GetLocalSpinAxis() const noexcept;
        [[nodiscard]] Maths::Vec3D GetWorldSpinAxis() const noexcept;
        [[nodiscard]] Maths::Vec3D GetFrameAngularVelocity() const noexcept override;

        // Laplace Sphere of Influence (SOI) and Hill sphere queries (SI units: m)
        void SetSphereOfInfluenceRadius(double radiusMetres) noexcept;
        void ClearSphereOfInfluenceOverride() noexcept;
        [[nodiscard]] bool HasSphereOfInfluenceOverride() const noexcept { return m_hasSphereOfInfluenceOverride; }
        [[nodiscard]] double GetSphereOfInfluenceOverride() const noexcept { return m_sphereOfInfluenceOverride; }

        [[nodiscard]] double GetSphereOfInfluenceRadius() const noexcept;
        [[nodiscard]] double GetHillSphereRadius() const noexcept;
        [[nodiscard]] bool IsPointInsideSphereOfInfluence(const Maths::Vec3D& worldPoint) const noexcept;

        // Analytical spherical bounding volume fallbacks when no explicit collider or near-surface mesh is attached
        [[nodiscard]] Maths::BoundingBoxD GetWorldBoundingBox() const noexcept override;
        [[nodiscard]] Maths::BoundingSphereD GetWorldBoundingSphere() const noexcept override;

    protected:
        void OnWorldTransformUpdated() noexcept override;
        void SynchroniseLocalRotationTransform() noexcept;
        void ExtractLocalScaleFromLocalMatrix() noexcept;
        [[nodiscard]] bool TryResolveOrbitalPrimaryParameters(
            double& outSemiMajorAxis,
            double& outEccentricity,
            double& outPrimaryMu
        ) const noexcept;

    protected:
        double       m_mass{ 0.0 };
        double       m_gravitationalParameter{ 0.0 };
        double       m_meanRadius{ DefaultMeanRadiusMetres };
        double       m_axialTiltRadians{ 0.0 };
        double       m_siderealRotationPeriodSeconds{ 0.0 };
        double       m_primeMeridianAtEpochRadians{ 0.0 };
        double       m_rotationPhaseRadians{ 0.0 };
        double       m_sphereOfInfluenceOverride{ 0.0 };
        Maths::Vec3D m_localScale{ 1.0, 1.0, 1.0 };
        bool         m_axialRotationEnabled{ true };
        bool         m_hasSphereOfInfluenceOverride{ false };
    };
}
