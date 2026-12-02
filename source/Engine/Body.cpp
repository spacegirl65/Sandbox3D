// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Body.h"
#include "Assets.h"

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr std::string_view DefaultMaterialAssetPath = "shared/materials/default.mat";
    }

    Body::Body(std::string_view name)
        : Base(name)
    {
        AssignDefaultMaterial();
        SynchroniseRenderItem();
    }

    Body::Body(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : Base(name)
        , m_meshHandle(meshHandle)
    {
        AssignDefaultMaterial();
        SynchroniseRenderItem();
    }

    Body::Body(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name)
        : Base(name)
        , m_meshHandle(meshHandle)
        , m_collider(std::move(collider))
    {
        AssignDefaultMaterial();
        SynchroniseRenderItem();
    }

    Body::Body(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : Base(name)
        , m_meshHandle(meshHandle)
        , m_materialHandle(materialHandle)
    {
        if (!m_materialHandle.IsValid())
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    Body::Body(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, AssetHandle<Material> materialHandle, std::string_view name)
        : Base(name)
        , m_meshHandle(meshHandle)
        , m_materialHandle(materialHandle)
        , m_collider(std::move(collider))
    {
        if (!m_materialHandle.IsValid())
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    Body::Body(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : Base(name)
        , m_mesh(std::move(mesh))
    {
        AssignDefaultMaterial();
        SynchroniseRenderItem();
    }

    Body::Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name)
        : Base(name)
        , m_mesh(std::move(mesh))
        , m_collider(std::move(collider))
    {
        AssignDefaultMaterial();
        SynchroniseRenderItem();
    }

    Body::Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : Base(name)
        , m_mesh(std::move(mesh))
        , m_material(std::move(material))
    {
        if (!m_material)
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    Body::Body(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::shared_ptr<Material> material, std::string_view name)
        : Base(name)
        , m_mesh(std::move(mesh))
        , m_collider(std::move(collider))
        , m_material(std::move(material))
    {
        if (!m_material)
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    void Body::AssignDefaultMaterial()
    {
        if (Assets::IsInitialised())
        {
            const AssetHandle<Material> defaultHandle = Assets::Load<Material>(DefaultMaterialAssetPath);
            if (defaultHandle.IsValid())
            {
                m_materialHandle = defaultHandle;
                m_material.reset();
                return;
            }
        }

        m_materialHandle = AssetHandle<Material>::Invalid();
        m_material       = Material::CreateDefault();
    }

    void Body::Update(float deltaTime)
    {
        const double dt = static_cast<double>(deltaTime);
        if (dt <= 0.0)
        {
            return;
        }

        // Skip Euler linear integration when translational motion is governed by an active Keplerian OrbitState
        const bool hasActiveOrbit = m_orbitState.has_value() && m_orbitState->enabled;
        if (!hasActiveOrbit && !m_worldVelocity.IsZero())
        {
            SetPosition(GetPosition() + m_worldVelocity * dt);
        }
    }

    void Body::SetPosition(const Maths::Vec3D& position)
    {
        Base::SetPosition(position);
    }

    void Body::SetWorldMatrix(const Maths::Mat4x4D& worldMatrix)
    {
        Base::SetWorldMatrix(worldMatrix);
    }

    void Body::SetVisible(bool visible) noexcept
    {
        Base::SetVisible(visible);
        SynchroniseRenderItem();
    }

    void Body::SetMesh(AssetHandle<Renderer::Mesh> meshHandle) noexcept
    {
        m_meshHandle = meshHandle;
        m_mesh.reset();
        SynchroniseRenderItem();
    }

    const Renderer::Mesh* Body::ResolveMesh() const noexcept
    {
        if (m_meshHandle.IsValid())
        {
            if (const Renderer::Mesh* resolved = Assets::TryGet(m_meshHandle))
            {
                return resolved;
            }
        }
        return m_mesh.get();
    }

    Renderer::Mesh* Body::ResolveMeshMutable() noexcept
    {
        if (m_meshHandle.IsValid())
        {
            if (Renderer::Mesh* resolved = Assets::TryGet(m_meshHandle))
            {
                return resolved;
            }
        }
        return m_mesh.get();
    }

    void Body::SetMesh(std::shared_ptr<Renderer::Mesh> mesh)
    {
        m_mesh       = std::move(mesh);
        m_meshHandle = AssetHandle<Renderer::Mesh>::Invalid();
        SynchroniseRenderItem();
    }

    void Body::SetMaterial(AssetHandle<Material> materialHandle) noexcept
    {
        m_materialHandle = materialHandle;
        m_material.reset();
        if (!m_materialHandle.IsValid())
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    const Material* Body::ResolveMaterial() const noexcept
    {
        if (m_materialHandle.IsValid())
        {
            if (const Material* resolved = Assets::TryGet(m_materialHandle))
            {
                return resolved;
            }
        }
        return m_material.get();
    }

    Material* Body::ResolveMaterialMutable() noexcept
    {
        if (m_materialHandle.IsValid())
        {
            if (Material* resolved = Assets::TryGet(m_materialHandle))
            {
                return resolved;
            }
        }
        return m_material.get();
    }

    void Body::SetMaterial(std::shared_ptr<Material> material)
    {
        m_materialHandle = AssetHandle<Material>::Invalid();
        m_material       = std::move(material);
        if (!m_material)
        {
            AssignDefaultMaterial();
        }
        SynchroniseRenderItem();
    }

    void Body::SetCollider(std::shared_ptr<Collider> collider)
    {
        m_collider = std::move(collider);
    }

    void Body::RemoveCollider() noexcept
    {
        m_collider.reset();
    }

    std::shared_ptr<BoxCollider> Body::SetBoxCollider(const Maths::Vec3D& halfExtents, const Maths::Vec3D& offset)
    {
        auto collider = std::make_shared<BoxCollider>(halfExtents, offset);
        SetCollider(collider);
        return collider;
    }

    std::shared_ptr<SphereCollider> Body::SetSphereCollider(double radius, const Maths::Vec3D& offset)
    {
        auto collider = std::make_shared<SphereCollider>(radius, offset);
        SetCollider(collider);
        return collider;
    }

    std::shared_ptr<CapsuleCollider> Body::SetCapsuleCollider(double radius, double cylinderHeight, const Maths::Vec3D& offset)
    {
        auto collider = std::make_shared<CapsuleCollider>(radius, cylinderHeight, offset);
        SetCollider(collider);
        return collider;
    }

    std::shared_ptr<CapsuleCollider> Body::SetCapsuleCollider(const Maths::Vec3D& point0, const Maths::Vec3D& point1, double radius)
    {
        auto collider = std::make_shared<CapsuleCollider>(point0, point1, radius);
        SetCollider(collider);
        return collider;
    }

    std::shared_ptr<Collider> Body::GenerateColliderFromMesh()
    {
        if (const Renderer::Mesh* resolvedMesh = ResolveMesh())
        {
            auto collider = BoxCollider::CreateFromMesh(*resolvedMesh);
            SetCollider(collider);
            return collider;
        }
        return nullptr;
    }

    bool Body::Intersects(const Body& other) const noexcept
    {
        if (!m_collider || !other.m_collider)
        {
            return false;
        }
        return m_collider->Intersects(*other.m_collider, m_worldMatrix, other.m_worldMatrix);
    }

    bool Body::Intersects(const Maths::RayD& ray, double* outDistance) const noexcept
    {
        if (!m_collider)
        {
            return false;
        }
        return m_collider->Intersects(ray, m_worldMatrix, outDistance);
    }

    Maths::BoundingBoxD Body::GetWorldBoundingBox() const noexcept
    {
        if (m_collider)
        {
            return m_collider->GetWorldBoundingBox(m_worldMatrix);
        }
        if (const Renderer::Mesh* resolvedMesh = ResolveMesh())
        {
            return Maths::BoundingBoxD(resolvedMesh->GetBoundingBox()).Transformed(m_worldMatrix);
        }
        const Maths::Vec3D pos = GetPosition();
        return Maths::BoundingBoxD(pos, pos);
    }

    Maths::BoundingSphereD Body::GetWorldBoundingSphere() const noexcept
    {
        if (m_collider)
        {
            return m_collider->GetWorldBoundingSphere(m_worldMatrix);
        }
        if (const Renderer::Mesh* resolvedMesh = ResolveMesh())
        {
            return Maths::BoundingSphereD(resolvedMesh->GetBoundingSphere()).Transformed(m_worldMatrix);
        }
        return Maths::BoundingSphereD(GetPosition(), 0.0);
    }

    std::span<const Renderer::RenderItem> Body::GetRenderItems() const noexcept
    {
        if (!HasMesh() || !m_isVisible)
        {
            return {};
        }
        SynchroniseRenderItem();
        return std::span<const Renderer::RenderItem>(&m_renderItem, 1);
    }

    void Body::SetLightChannels(uint32_t channels) noexcept
    {
        m_lightChannels = channels;
        m_renderItem.lightChannels = channels;
    }

    void Body::SetOrbitState(const OrbitState& orbitState) noexcept
    {
        m_orbitState = orbitState;
    }

    void Body::ClearOrbitState() noexcept
    {
        m_orbitState.reset();
    }

    void Body::OnWorldTransformUpdated() noexcept
    {
        SynchroniseRenderItem();
    }

    void Body::SynchroniseRenderItem() const noexcept
    {
        m_renderItem.meshHandle     = m_meshHandle;
        m_renderItem.materialHandle = m_materialHandle;
        m_renderItem.mesh           = m_mesh;
        m_renderItem.material       = m_material;
        m_renderItem.worldMatrix    = m_worldMatrix;
        m_renderItem.lightChannels  = m_lightChannels;
        m_renderItem.isVisible      = m_isVisible;
        m_renderItem.name           = m_name;
        m_renderItem.owner          = this;
    }
}
