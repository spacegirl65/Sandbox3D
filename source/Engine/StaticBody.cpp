// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "StaticBody.h"

namespace Sandbox3D::Engine
{
    StaticBody::StaticBody(std::string_view name)
        : Body(name)
    {
    }

    StaticBody::StaticBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : Body(meshHandle, name)
    {
    }

    StaticBody::StaticBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name)
        : Body(meshHandle, std::move(collider), name)
    {
    }

    StaticBody::StaticBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : Body(meshHandle, materialHandle, name)
    {
    }

    StaticBody::StaticBody(
        AssetHandle<Renderer::Mesh> meshHandle,
        std::shared_ptr<Collider> collider,
        AssetHandle<Material> materialHandle,
        std::string_view name
    )
        : Body(meshHandle, std::move(collider), materialHandle, name)
    {
    }

    StaticBody::StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : Body(std::move(mesh), name)
    {
    }

    StaticBody::StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name)
        : Body(std::move(mesh), std::move(collider), name)
    {
    }

    StaticBody::StaticBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : Body(std::move(mesh), std::move(material), name)
    {
    }

    StaticBody::StaticBody(
        std::shared_ptr<Renderer::Mesh> mesh,
        std::shared_ptr<Collider> collider,
        std::shared_ptr<Material> material,
        std::string_view name
    )
        : Body(std::move(mesh), std::move(collider), std::move(material), name)
    {
    }

    void StaticBody::Update([[maybe_unused]] const UpdateContext& context)
    {
        // Immovable entity: intentionally bypasses per-tick linear velocity integration and tiered tick callbacks
    }

    void StaticBody::Update([[maybe_unused]] float deltaTime)
    {
        // Immovable entity: intentionally bypasses per-tick linear velocity integration
    }

    void StaticBody::SetVelocity([[maybe_unused]] const Maths::Vec3D& velocity) noexcept
    {
        m_worldVelocity = Maths::Vec3D::Zero();
    }

    void StaticBody::SetPosition(const Maths::Vec3D& position)
    {
        Body::SetPosition(position);
        InvalidateCachedBounds();
        ++m_staticStateRevision;
    }

    void StaticBody::SetWorldMatrix(const Maths::Mat4x4D& worldMatrix)
    {
        Body::SetWorldMatrix(worldMatrix);
        InvalidateCachedBounds();
        ++m_staticStateRevision;
    }

    void StaticBody::SetVisible(bool visible) noexcept
    {
        Body::SetVisible(visible);
        ++m_staticStateRevision;
    }

    void StaticBody::SetMesh(AssetHandle<Renderer::Mesh> meshHandle) noexcept
    {
        Body::SetMesh(meshHandle);
        InvalidateCachedBounds();
        ++m_staticStateRevision;
    }

    void StaticBody::SetMesh(std::shared_ptr<Renderer::Mesh> mesh)
    {
        Body::SetMesh(std::move(mesh));
        InvalidateCachedBounds();
        ++m_staticStateRevision;
    }

    void StaticBody::SetMaterial(AssetHandle<Material> materialHandle) noexcept
    {
        Body::SetMaterial(materialHandle);
        ++m_staticStateRevision;
    }

    void StaticBody::SetMaterial(std::shared_ptr<Material> material)
    {
        Body::SetMaterial(std::move(material));
        ++m_staticStateRevision;
    }

    void StaticBody::SetCollider(std::shared_ptr<Collider> collider)
    {
        Body::SetCollider(std::move(collider));
        InvalidateCachedBounds();
    }

    void StaticBody::RemoveCollider() noexcept
    {
        Body::RemoveCollider();
        InvalidateCachedBounds();
    }

    void StaticBody::SetLightChannels(uint32_t channels) noexcept
    {
        Body::SetLightChannels(channels);
        ++m_staticStateRevision;
    }

    Maths::BoundingBoxD StaticBody::GetWorldBoundingBox() const noexcept
    {
        RefreshCachedBoundsIfNeeded();
        return m_cachedWorldBox;
    }

    Maths::BoundingSphereD StaticBody::GetWorldBoundingSphere() const noexcept
    {
        RefreshCachedBoundsIfNeeded();
        return m_cachedWorldSphere;
    }

    void StaticBody::OnWorldTransformUpdated() noexcept
    {
        Body::OnWorldTransformUpdated();
        InvalidateCachedBounds();
        ++m_staticStateRevision;
    }

    void StaticBody::InvalidateCachedBounds() noexcept
    {
        m_boundsDirty = true;
        m_boundsResolvedFromAsset = false;
    }

    void StaticBody::RefreshCachedBoundsIfNeeded() const noexcept
    {
        // Re-evaluate if dirty or if a deferred mesh asset handle resolved after an earlier fallback query
        const bool pendingMeshJustResolved = (!m_collider && m_meshHandle.IsValid() && !m_boundsResolvedFromAsset && ResolveMesh() != nullptr);
        if (!m_boundsDirty && !pendingMeshJustResolved)
        {
            return;
        }

        m_cachedWorldBox    = Body::GetWorldBoundingBox();
        m_cachedWorldSphere = Body::GetWorldBoundingSphere();
        m_boundsResolvedFromAsset = (m_collider != nullptr) || (ResolveMesh() != nullptr);
        m_boundsDirty       = false;
    }
}
