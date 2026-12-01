// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AssetHandle.h"
#include "Base.h"
#include "Collider.h"
#include "LightChannel.h"
#include "OrbitState.h"
#include "Renderer/Material.h"
#include "Renderer/Mesh.h"
#include "Renderer/RenderItem.h"

#include <memory>
#include <optional>
#include <span>
#include <string_view>

namespace Sandbox3D::Engine
{
    using Renderer::Material;

    // Represents a physical simulation entity possessing a visual mesh and an optional spatial collider
    class Body : public Base
    {
    public:
        explicit Body(std::string_view name = "Body");
        explicit Body(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "Body");
        Body(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name = "Body");
        Body(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "Body");
        Body(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, AssetHandle<Material> materialHandle, std::string_view name = "Body");
        explicit Body(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "Body");
        Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name = "Body");
        Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "Body");
        Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::shared_ptr<Material> material, std::string_view name = "Body");
        ~Body() override = default;

        Body(const Body&) = delete;
        Body& operator=(const Body&) = delete;
        Body(Body&&) noexcept = default;
        Body& operator=(Body&&) noexcept = default;

        // Core polymorphic update loop (to be extended by physics systems or specialised subclasses)
        void Update(float deltaTime) override;
        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "Body"; }

        // Spatial transform configuration overrides
        void SetPosition(const Maths::Vec3D& position) override;
        void SetWorldMatrix(const Maths::Mat4x4D& worldMatrix) override;
        void SetVisible(bool visible) noexcept override;

        // Visual mesh handle and resolution accessors
        [[nodiscard]] AssetHandle<Renderer::Mesh> GetMeshHandle() const noexcept { return m_meshHandle; }
        virtual void SetMesh(AssetHandle<Renderer::Mesh> meshHandle) noexcept;
        [[nodiscard]] const Renderer::Mesh* ResolveMesh() const noexcept;
        [[nodiscard]] Renderer::Mesh* ResolveMeshMutable() noexcept;
        [[nodiscard]] bool HasMesh() const noexcept { return ResolveMesh() != nullptr; }
        [[nodiscard]] std::shared_ptr<Renderer::Mesh> GetCustomMesh() const noexcept { return m_mesh; }
        [[nodiscard]] std::shared_ptr<Renderer::Mesh> GetMesh() const noexcept { return m_mesh; }
        virtual void SetMesh(std::shared_ptr<Renderer::Mesh> mesh);

        // Material handle and resolution accessors
        [[nodiscard]] AssetHandle<Material> GetMaterialHandle() const noexcept { return m_materialHandle; }
        virtual void SetMaterial(AssetHandle<Material> materialHandle) noexcept;
        [[nodiscard]] const Material* ResolveMaterial() const noexcept;
        [[nodiscard]] Material* ResolveMaterialMutable() noexcept;
        [[nodiscard]] bool HasMaterial() const noexcept { return ResolveMaterial() != nullptr; }
        [[nodiscard]] std::shared_ptr<Material> GetCustomMaterial() const noexcept { return m_material; }
        [[nodiscard]] std::shared_ptr<Material> GetMaterial() const noexcept { return m_material; }
        virtual void SetMaterial(std::shared_ptr<Material> material);

        // Spatial collider access & configuration
        [[nodiscard]] bool HasCollider() const noexcept { return m_collider != nullptr; }
        [[nodiscard]] std::shared_ptr<Collider> GetCollider() const noexcept { return m_collider; }
        virtual void SetCollider(std::shared_ptr<Collider> collider);
        virtual void RemoveCollider() noexcept;

        // Spatial collider type queries via member properties
        [[nodiscard]] std::string_view GetColliderTypeName() const noexcept { return m_collider ? m_collider->GetTypeName() : "None"; }
        [[nodiscard]] bool IsBoxCollider() const noexcept { return m_collider && m_collider->IsBox(); }
        [[nodiscard]] bool IsSphereCollider() const noexcept { return m_collider && m_collider->IsSphere(); }
        [[nodiscard]] bool IsCapsuleCollider() const noexcept { return m_collider && m_collider->IsCapsule(); }
        [[nodiscard]] bool IsTerrainCollider() const noexcept { return m_collider && m_collider->IsTerrain(); }

        template<typename T>
        [[nodiscard]] bool HasColliderOfType() const noexcept
        {
            return m_collider && m_collider->Is<T>();
        }

        template<typename T>
        [[nodiscard]] std::shared_ptr<T> GetColliderAs() const noexcept
        {
            return std::dynamic_pointer_cast<T>(m_collider);
        }

        // Convenience collider creation helpers
        std::shared_ptr<BoxCollider> SetBoxCollider(const Maths::Vec3D& halfExtents, const Maths::Vec3D& offset = Maths::Vec3D{ 0.0, 0.0, 0.0 });
        std::shared_ptr<SphereCollider> SetSphereCollider(double radius, const Maths::Vec3D& offset = Maths::Vec3D{ 0.0, 0.0, 0.0 });
        std::shared_ptr<CapsuleCollider> SetCapsuleCollider(double radius, double cylinderHeight, const Maths::Vec3D& offset = Maths::Vec3D{ 0.0, 0.0, 0.0 });
        std::shared_ptr<CapsuleCollider> SetCapsuleCollider(const Maths::Vec3D& point0, const Maths::Vec3D& point1, double radius);
        std::shared_ptr<Collider> GenerateColliderFromMesh();

        // Spatial & collision query interface
        [[nodiscard]] bool Intersects(const Body& other) const noexcept;
        [[nodiscard]] bool Intersects(const Maths::RayD& ray, double* outDistance = nullptr) const noexcept;
        [[nodiscard]] virtual Maths::BoundingBoxD GetWorldBoundingBox() const noexcept;
        [[nodiscard]] virtual Maths::BoundingSphereD GetWorldBoundingSphere() const noexcept;

        // Kinematics and world velocity (Vec3)
        [[nodiscard]] const Maths::Vec3D& GetVelocity() const noexcept { return m_worldVelocity; }
        virtual void SetVelocity(const Maths::Vec3D& velocity) noexcept { m_worldVelocity = velocity; }
        [[nodiscard]] Maths::Vec3D GetFrameLinearVelocity() const noexcept override { return m_worldVelocity; }

        // Optional pure-data orbital state
        [[nodiscard]] bool HasOrbitState() const noexcept { return m_orbitState.has_value(); }
        [[nodiscard]] const std::optional<OrbitState>& GetOrbitState() const noexcept { return m_orbitState; }
        [[nodiscard]] const OrbitState* TryGetOrbitState() const noexcept { return m_orbitState ? &(*m_orbitState) : nullptr; }
        [[nodiscard]] OrbitState* GetOrbitStateMutable() noexcept { return m_orbitState ? &(*m_orbitState) : nullptr; }
        void SetOrbitState(const OrbitState& orbitState) noexcept;
        void ClearOrbitState() noexcept;

        // Ground contact state
        [[nodiscard]] bool IsGrounded() const noexcept { return m_isGrounded; }
        void SetGrounded(bool grounded) noexcept { m_isGrounded = grounded; }

        // Lighting channel configuration
        [[nodiscard]] uint32_t GetLightChannels() const noexcept { return m_lightChannels; }
        virtual void SetLightChannels(uint32_t channels) noexcept;

        // Renderable query interface overrides
        [[nodiscard]] bool IsRenderable() const noexcept override { return HasMesh(); }
        [[nodiscard]] std::span<const Renderer::RenderItem> GetRenderItems() const noexcept override;

    protected:
        void OnWorldTransformUpdated() noexcept override;
        void SynchroniseRenderItem() const noexcept;
        void AssignDefaultMaterial();

    protected:
        AssetHandle<Renderer::Mesh>       m_meshHandle{};
        AssetHandle<Material>             m_materialHandle{};
        std::shared_ptr<Renderer::Mesh>   m_mesh;
        std::shared_ptr<Collider>         m_collider;
        std::shared_ptr<Material>         m_material;
        uint32_t                          m_lightChannels{ LightChannel::Default };
        mutable Renderer::RenderItem      m_renderItem;
        Maths::Vec3D                      m_worldVelocity{ 0.0, 0.0, 0.0 };
        bool                              m_isGrounded{ false };
        std::optional<OrbitState>         m_orbitState;
    };
}

