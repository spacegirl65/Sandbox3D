// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Body.h"

namespace Sandbox3D::Engine
{
    // Immovable physical entity for architectural structures, surface props, and fixed orbital stations
    // Skips per-tick linear velocity integration and caches world-space bounding volumes until explicitly transformed
    class StaticBody : public Body
    {
    public:
        explicit StaticBody(std::string_view name = "StaticBody");
        explicit StaticBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "StaticBody");
        StaticBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name = "StaticBody");
        StaticBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "StaticBody");
        StaticBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, AssetHandle<Material> materialHandle, std::string_view name = "StaticBody");
        explicit StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "StaticBody");
        StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name = "StaticBody");
        StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "StaticBody");
        StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::shared_ptr<Material> material, std::string_view name = "StaticBody");
        ~StaticBody() override = default;

        StaticBody(const StaticBody&) = delete;
        StaticBody& operator=(const StaticBody&) = delete;
        StaticBody(StaticBody&&) noexcept = default;
        StaticBody& operator=(StaticBody&&) noexcept = default;

        // Static classification and no-op per-tick velocity integration overrides
        [[nodiscard]] bool IsStatic() const noexcept override { return true; }
        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "StaticBody"; }
        void Update(const UpdateContext& context) override;
        void Update(float deltaTime) override;

        // Immovable velocity override (locks linear velocity to zero)
        void SetVelocity(const Maths::Vec3D& velocity) noexcept override;

        // Transform, visual, and collider mutation overrides that invalidate cached bounds and bump static revision
        void SetPosition(const Maths::Vec3D& position) override;
        void SetWorldMatrix(const Maths::Mat4x4D& worldMatrix) override;
        void SetVisible(bool visible) noexcept override;
        void SetMesh(AssetHandle<Renderer::Mesh> meshHandle) noexcept override;
        void SetMesh(std::shared_ptr<Renderer::Mesh> mesh) override;
        void SetMaterial(AssetHandle<Material> materialHandle) noexcept override;
        void SetMaterial(std::shared_ptr<Material> material) override;
        void SetCollider(std::shared_ptr<Collider> collider) override;
        void RemoveCollider() noexcept override;
        void SetLightChannels(uint32_t channels) noexcept override;

        // Cached world-space bounding volume queries
        [[nodiscard]] Maths::BoundingBoxD GetWorldBoundingBox() const noexcept override;
        [[nodiscard]] Maths::BoundingSphereD GetWorldBoundingSphere() const noexcept override;

        // Monotonic state revision counter allowing Scene static render caches to self-invalidate on editor edits
        [[nodiscard]] uint64_t GetStaticStateRevision() const noexcept { return m_staticStateRevision; }
        void InvalidateCachedBounds() noexcept;

    protected:
        void OnWorldTransformUpdated() noexcept override;

    private:
        void RefreshCachedBoundsIfNeeded() const noexcept;

    private:
        uint64_t                        m_staticStateRevision{ 1u };
        mutable bool                    m_boundsDirty{ true };
        mutable bool                    m_boundsResolvedFromAsset{ false };
        mutable Maths::BoundingBoxD     m_cachedWorldBox{};
        mutable Maths::BoundingSphereD  m_cachedWorldSphere{};
    };
}
