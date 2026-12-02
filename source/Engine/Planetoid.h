// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AtmosphereConstants.h"
#include "CelestialBody.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace Sandbox3D::Engine
{
    // Abstract polymorphic interface for spherical / cubed-sphere planetary terrain surfaces owned by a Planetoid
    class PlanetoidSurface
    {
    public:
        virtual ~PlanetoidSurface() = default;

        // Samples radial terrain elevation offset (m) relative to the reference triaxial ellipsoid along a unit body-local direction
        [[nodiscard]] virtual double SampleElevation([[maybe_unused]] const Maths::Vec3D& localUnitDirection) const noexcept
        {
            return 0.0;
        }

        // Updates surface quadtree / patch LOD selection from the observer's body-local coordinates and vertical field of view
        virtual void UpdateLod(
            [[maybe_unused]] const Maths::Vec3D& cameraBodyLocalPosition,
            [[maybe_unused]] double viewportVerticalFovRadians
        ) noexcept
        {
        }

        // Appends active surface patch RenderItems for the current frame
        virtual void CollectRenderItems([[maybe_unused]] std::vector<Renderer::RenderItem>& outItems) const
        {
        }
    };

    // Parameter bundle for generic Planetoid construction without per-world factory methods
    struct PlanetoidParameters
    {
        std::string_view                      name{ "Planetoid" };
        double                                gravitationalParameter{ 0.0 };
        Maths::Vec3D                          triaxialRadii{ CelestialBody::DefaultMeanRadiusMetres, CelestialBody::DefaultMeanRadiusMetres, CelestialBody::DefaultMeanRadiusMetres };
        double                                meanRadius{ 0.0 };
        double                                axialTiltRadians{ 0.0 };
        double                                siderealRotationPeriodSeconds{ 0.0 };
        double                                primeMeridianAtEpochRadians{ 0.0 };
        uint64_t                              surfaceSeed{ 0x43455245535F3031ull };
        double                                geometricAlbedo{ 0.12 };
        double                                bondAlbedo{ 0.05 };
        Maths::Vec3                           surfaceTintColour{ 0.5f, 0.5f, 0.5f };
        std::optional<AtmosphereParameters>   atmosphere{};
        std::shared_ptr<CelestialBody>        centralBody{};
        std::optional<Maths::KeplerianOrbitD> orbitElements{};
    };

    // Represents a rocky, icy, or gaseous planetary body (planet, dwarf planet, moon, or asteroid)
    // Owns triaxial/oblate radii, surface seed and albedo photometry, optional atmosphere, and a spherical terrain surface slot
    class Planetoid : public CelestialBody
    {
    public:
        static constexpr uint64_t DefaultSurfaceSeed     = 0x43455245535F3031ull;
        static constexpr double   DefaultGeometricAlbedo = 0.12;
        static constexpr double   DefaultBondAlbedo      = 0.05;

        explicit Planetoid(std::string_view name = "Planetoid");
        explicit Planetoid(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "Planetoid");
        Planetoid(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "Planetoid");
        explicit Planetoid(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "Planetoid");
        Planetoid(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "Planetoid");
        ~Planetoid() override = default;

        Planetoid(const Planetoid&) = delete;
        Planetoid& operator=(const Planetoid&) = delete;
        Planetoid(Planetoid&&) noexcept = default;
        Planetoid& operator=(Planetoid&&) noexcept = default;

        // Generic factories constructing a Planetoid from a parameter bundle or direct parameters
        [[nodiscard]] static std::shared_ptr<Planetoid> Create(const PlanetoidParameters& parameters);
        [[nodiscard]] static std::shared_ptr<Planetoid> Create(
            std::string_view name,
            double gravitationalParameter,
            const Maths::Vec3D& triaxialRadii,
            double meanRadius = 0.0,
            double axialTiltRadians = 0.0,
            double siderealRotationPeriodSeconds = 0.0,
            double primeMeridianAtEpochRadians = 0.0,
            uint64_t surfaceSeed = DefaultSurfaceSeed,
            double geometricAlbedo = DefaultGeometricAlbedo,
            double bondAlbedo = DefaultBondAlbedo,
            const Maths::Vec3& surfaceTintColour = Maths::Vec3(0.5f, 0.5f, 0.5f),
            const std::optional<AtmosphereParameters>& atmosphere = std::nullopt,
            const std::shared_ptr<CelestialBody>& centralBody = nullptr,
            const std::optional<Maths::KeplerianOrbitD>& orbitElements = std::nullopt
        );

        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "Planetoid"; }

        // Triaxial (a_x, b_polar_y, c_z), oblate, and volumetric mean radii (SI units: m)
        void SetMeanRadius(double radiusMetres) noexcept override;
        void SetOblateRadii(double equatorialRadiusMetres, double polarRadiusMetres) noexcept;
        void SetTriaxialRadii(const Maths::Vec3D& radiiMetres, double explicitMeanRadiusMetres = 0.0) noexcept;

        [[nodiscard]] const Maths::Vec3D& GetTriaxialRadii() const noexcept { return m_triaxialRadii; }
        [[nodiscard]] double GetEquatorialRadius() const noexcept;
        [[nodiscard]] double GetPolarRadius() const noexcept { return m_triaxialRadii.y; }
        [[nodiscard]] double GetMaximumRadius() const noexcept;
        [[nodiscard]] double GetPolarFlattening() const noexcept;

        // Evaluates exact triaxial ellipsoid and terrain-displaced surface radii along a body-local direction (m)
        [[nodiscard]] double EvaluateEllipsoidRadiusInDirection(const Maths::Vec3D& localDirection) const noexcept;
        [[nodiscard]] double EvaluateSurfaceRadiusInDirection(const Maths::Vec3D& localDirection) const noexcept;
        [[nodiscard]] double EvaluateAltitudeAboveSurface(const Maths::Vec3D& worldPoint) const noexcept;
        [[nodiscard]] Maths::Vec3D EvaluateGravitationalAccelerationAtPoint(const Maths::Vec3D& worldPoint) const noexcept;

        // Deterministic procedural seed, geometric/Bond albedo, reflectance tint, and equilibrium temperature
        void SetSurfaceSeed(uint64_t seed) noexcept { m_surfaceSeed = seed; }
        [[nodiscard]] uint64_t GetSurfaceSeed() const noexcept { return m_surfaceSeed; }

        void SetGeometricAlbedo(double geometricAlbedo) noexcept;
        [[nodiscard]] double GetGeometricAlbedo() const noexcept { return m_geometricAlbedo; }

        void SetBondAlbedo(double bondAlbedo) noexcept;
        [[nodiscard]] double GetBondAlbedo() const noexcept { return m_bondAlbedo; }

        void SetSurfaceTintColour(const Maths::Vec3& linearRgbTint) noexcept;
        [[nodiscard]] const Maths::Vec3& GetSurfaceTintColour() const noexcept { return m_surfaceTintColour; }

        [[nodiscard]] double EvaluateEquilibriumTemperature(double incidentIrradianceWm2) const noexcept;

        // Optional physical atmosphere configuration (empty for airless worlds such as 1 Ceres)
        [[nodiscard]] bool HasAtmosphere() const noexcept { return m_atmosphere.has_value(); }
        [[nodiscard]] const std::optional<AtmosphereParameters>& GetAtmosphere() const noexcept { return m_atmosphere; }
        [[nodiscard]] const AtmosphereParameters* TryGetAtmosphere() const noexcept { return m_atmosphere ? &(*m_atmosphere) : nullptr; }
        [[nodiscard]] AtmosphereParameters* GetAtmosphereMutable() noexcept { return m_atmosphere ? &(*m_atmosphere) : nullptr; }
        void SetAtmosphere(const AtmosphereParameters& parameters) noexcept;
        void ClearAtmosphere() noexcept;
        [[nodiscard]] double GetAtmosphereTopRadius() const noexcept;
        [[nodiscard]] double GetAtmosphereThickness() const noexcept;

        // Owned spherical / cubed-sphere terrain surface component slot
        [[nodiscard]] bool HasSurface() const noexcept { return m_surface != nullptr; }
        [[nodiscard]] std::shared_ptr<PlanetoidSurface> GetSurface() const noexcept { return m_surface; }
        void SetSurface(std::shared_ptr<PlanetoidSurface> surface) noexcept;
        void ClearSurface() noexcept;

        // Renderable query and bounding volume overrides accounting for triaxial radii and custom spherical surface patches
        [[nodiscard]] bool IsRenderable() const noexcept override;
        [[nodiscard]] std::span<const Renderer::RenderItem> GetRenderItems() const noexcept override;
        [[nodiscard]] Maths::BoundingBoxD GetWorldBoundingBox() const noexcept override;
        [[nodiscard]] Maths::BoundingSphereD GetWorldBoundingSphere() const noexcept override;

    private:
        void SynchroniseAtmospherePlanetRadius(double previousMeanRadius, double newMeanRadius) noexcept;

    private:
        Maths::Vec3D                            m_triaxialRadii{ DefaultMeanRadiusMetres, DefaultMeanRadiusMetres, DefaultMeanRadiusMetres };
        uint64_t                                m_surfaceSeed{ DefaultSurfaceSeed };
        double                                  m_geometricAlbedo{ DefaultGeometricAlbedo };
        double                                  m_bondAlbedo{ DefaultBondAlbedo };
        Maths::Vec3                             m_surfaceTintColour{ 0.5f, 0.5f, 0.5f };
        std::optional<AtmosphereParameters>     m_atmosphere{};
        std::shared_ptr<PlanetoidSurface>       m_surface{};
        mutable std::vector<Renderer::RenderItem> m_surfaceRenderItems{};
    };
}
