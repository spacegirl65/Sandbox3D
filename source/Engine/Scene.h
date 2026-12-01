// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Base.h"
#include "Body.h"
#include "Camera.h"
#include "Character.h"
#include "Light.h"
#include "RigidBody.h"
#include "StaticBody.h"
#include "UpdateContext.h"
#include "Renderer/RenderItem.h"

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Sandbox3D::Engine
{
    // Captures per-entity state for play-session snapshot and restore
    struct ObjectSnapshot
    {
        std::shared_ptr<Base> object;
        std::string           name;
        bool                  isActive{ true };
        bool                  isVisible{ true };
        Maths::Mat4x4D        worldMatrix{ Maths::Mat4x4D::Identity() };
        Maths::Mat4x4D        localMatrix{ Maths::Mat4x4D::Identity() };
        std::weak_ptr<Base>   parent;

        bool                             hasBody{ false };
        AssetHandle<Renderer::Mesh>      meshHandle{};
        AssetHandle<Material>            materialHandle{};
        std::shared_ptr<Renderer::Mesh>  mesh;
        std::shared_ptr<Collider>        collider;
        std::shared_ptr<Material>        material;
        uint32_t                         lightChannels{ LightChannel::Default };
        Maths::Vec3D                     velocity{ 0.0, 0.0, 0.0 };
        bool                             isGrounded{ false };

        bool                             hasRigidBody{ false };
        double                           mass{ RigidBody::DefaultMassKg };
        Maths::Mat3x3D                   localInertiaTensor{ Maths::Mat3x3D::Identity() };
        Maths::Vec3D                     centerOfMassOffset{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                     angularVelocity{ 0.0, 0.0, 0.0 };
        double                           linearDamping{ 0.0 };
        double                           angularDamping{ 0.0 };
        bool                             isKinematic{ false };
        bool                             lockRotation{ false };
        bool                             autoComputeInertia{ true };
        bool                             useLocalReferenceFrame{ true };
        bool                             applyInertialFrameForces{ false };
        Maths::Vec3D                     localLinearVelocity{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                     localAngularVelocity{ 0.0, 0.0, 0.0 };

        bool                             hasCharacter{ false };
        double                           headPivotHeight{ 0.0 };
        double                           eyeDistance{ 0.0 };
        Maths::Vec3D                     eyeOffset{ 0.0, 0.0, 0.0 };
        double                           yaw{ 0.0 };
        double                           pitch{ 0.0 };

        bool                             hasCamera{ false };
        bool                             isPerspective{ true };
        float                            fovY{ 0.0f };
        float                            aspectRatio{ 1.0f };
        float                            nearZ{ 0.1f };
        float                            farZ{ 1000.0f };
        float                            orthoWidth{ 16.0f };
        float                            orthoHeight{ 9.0f };
        Maths::Vec3D                     cameraTarget{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                     cameraUp{ 0.0, 1.0, 0.0 };

        bool                             hasLight{ false };
        LightType                        lightType{ LightType::Directional };
        uint32_t                         lightChannelMask{ LightChannel::All };
        Maths::Vec4                      lightColor{ 1.0f, 1.0f, 1.0f, 1.0f };
        Maths::Vec4                      lightAmbient{ 0.0f, 0.0f, 0.0f, 1.0f };
        Maths::Vec4                      lightAttenuation{ 1.0f, 0.0f, 0.0f, 0.0f };
        float                            colourTemperature{ 6500.0f };
        float                            intensity{ 1.0f };
        float                            range{ 100.0f };
        float                            innerSpotAngle{ 0.5f };
        float                            outerSpotAngle{ 0.7f };
    };

    // Captures full scene membership and entity states before a play session
    struct SceneSnapshot
    {
        std::string                                          name;
        std::vector<ObjectSnapshot>                          objectSnapshots;
        std::vector<std::shared_ptr<Base>>  objects;
        std::vector<std::shared_ptr<Body>>  bodies;
        std::vector<std::shared_ptr<Light>> lights;
        std::shared_ptr<Camera>             camera;
        std::shared_ptr<Character>          character;
        std::shared_ptr<Light>              sunLight;
        std::vector<Renderer::RenderItem>   renderItems;
    };

    // Represents a 3D scene responsible solely for object creation, storage, lookup, and lifetime management
    class Scene final
    {
    public:
        explicit Scene(std::string name = "Untitled Scene");
        ~Scene() = default;

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;
        Scene(Scene&&) noexcept = default;
        Scene& operator=(Scene&&) noexcept = default;

        [[nodiscard]] const std::string& GetName() const noexcept { return m_name; }
        void SetName(std::string name) noexcept { m_name = std::move(name); }

        // Base object creation, removal, and lookup
        void AddObject(std::shared_ptr<Base> object);
        template<typename T, typename... Args>
        std::shared_ptr<T> CreateObject(Args&&... args)
        {
            auto object = std::make_shared<T>(std::forward<Args>(args)...);
            AddObject(object);
            return object;
        }
        void RemoveObject(std::string_view name);
        void RemoveObject(uint32_t id);
        [[nodiscard]] std::span<const std::shared_ptr<Base>> GetObjects() const noexcept { return m_objects; }
        [[nodiscard]] std::shared_ptr<Base> FindObject(std::string_view name) const noexcept;
        [[nodiscard]] std::shared_ptr<Base> FindObject(uint32_t id) const noexcept;
        template<typename T>
        [[nodiscard]] std::shared_ptr<T> FindObject(std::string_view name) const noexcept
        {
            return std::dynamic_pointer_cast<T>(FindObject(name));
        }

        // Physical body creation, removal, and lookup (partitioned into static and dynamic sets)
        void AddBody(std::shared_ptr<Body> body);
        template<typename T, typename... Args>
        std::shared_ptr<T> CreateBody(Args&&... args)
        {
            static_assert(std::is_base_of_v<Body, T>, "T must derive from Engine::Body");
            auto body = std::make_shared<T>(std::forward<Args>(args)...);
            AddBody(body);
            return body;
        }
        template<typename... Args>
        std::shared_ptr<StaticBody> CreateStaticBody(Args&&... args)
        {
            auto staticBody = std::make_shared<StaticBody>(std::forward<Args>(args)...);
            AddBody(staticBody);
            return staticBody;
        }
        void RemoveBody(std::string_view name);
        void RemoveBody(uint32_t id);
        [[nodiscard]] std::span<const std::shared_ptr<Body>> GetBodies() const noexcept { return m_bodies; }
        [[nodiscard]] std::span<const std::shared_ptr<Body>> GetStaticBodies() const noexcept { return m_staticBodies; }
        [[nodiscard]] std::span<const std::shared_ptr<Body>> GetDynamicBodies() const noexcept { return m_dynamicBodies; }
        [[nodiscard]] std::shared_ptr<Body> FindBody(std::string_view name) const noexcept;
        template<typename T>
        [[nodiscard]] std::shared_ptr<T> FindBody(std::string_view name) const noexcept
        {
            return std::dynamic_pointer_cast<T>(FindBody(name));
        }

        void InvalidateStaticRenderCache() noexcept { m_staticRenderCacheDirty = true; }

        // Explicit render item registration and collection
        void AddRenderItem(Renderer::RenderItem item);
        void AddRenderItem(AssetHandle<Renderer::Mesh> meshHandle, const Maths::Mat4x4D& worldMatrix = Maths::Mat4x4D::Identity(), const std::string& name = {});
        void AddRenderItem(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Renderer::Material> materialHandle, const Maths::Mat4x4D& worldMatrix = Maths::Mat4x4D::Identity(), const std::string& name = {});
        void AddRenderItem(std::shared_ptr<Renderer::Mesh> mesh, const Maths::Mat4x4D& worldMatrix = Maths::Mat4x4D::Identity(), const std::string& name = {});
        void AddRenderItem(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Renderer::Material> material, const Maths::Mat4x4D& worldMatrix = Maths::Mat4x4D::Identity(), const std::string& name = {});
        void RemoveRenderItem(std::string_view name);
        void ClearRenderItems() noexcept;
        void CollectRenderItems(std::vector<Renderer::RenderItem>& outItems) const;
        [[nodiscard]] std::span<const Renderer::RenderItem> GetRenderItems() const noexcept;
        [[nodiscard]] Renderer::RenderItem* FindRenderItem(std::string_view name) noexcept;
        [[nodiscard]] const Renderer::RenderItem* FindRenderItem(std::string_view name) const noexcept;

        // Light creation, removal, and lookup
        void AddLight(std::shared_ptr<Light> light);
        template<typename... Args>
        std::shared_ptr<Light> CreateLight(Args&&... args)
        {
            auto light = std::make_shared<Light>(std::forward<Args>(args)...);
            AddLight(light);
            return light;
        }
        void RemoveLight(std::string_view name);
        void RemoveLight(uint32_t id);
        [[nodiscard]] std::span<const std::shared_ptr<Light>> GetLights() const noexcept { return m_lights; }
        [[nodiscard]] size_t GetLightCount() const noexcept { return m_lights.size(); }
        [[nodiscard]] std::shared_ptr<Light> FindLight(std::string_view name) const noexcept;
        [[nodiscard]] Light* GetLight() noexcept { return m_sunLight ? m_sunLight.get() : (!m_lights.empty() ? m_lights.front().get() : nullptr); }
        [[nodiscard]] const Light* GetLight() const noexcept { return m_sunLight ? m_sunLight.get() : (!m_lights.empty() ? m_lights.front().get() : nullptr); }
        [[nodiscard]] Light* GetSunLight() noexcept { return m_sunLight.get(); }
        [[nodiscard]] const Light* GetSunLight() const noexcept { return m_sunLight.get(); }
        void SetSunLight(std::shared_ptr<Light> sunLight) noexcept { m_sunLight = std::move(sunLight); }
        [[nodiscard]] std::span<const Renderer::GpuLight> GetLightData(const Maths::Vec3D& cameraPosition) const noexcept;

        // Primary scene entity references
        void SetCamera(std::shared_ptr<Camera> camera) noexcept { m_camera = std::move(camera); }
        [[nodiscard]] Camera* GetCamera() noexcept { return m_camera.get(); }
        [[nodiscard]] const Camera* GetCamera() const noexcept { return m_camera.get(); }

        void SetCharacter(std::shared_ptr<Character> character) noexcept { m_character = std::move(character); }
        [[nodiscard]] std::shared_ptr<Character> GetCharacter() const noexcept { return m_character; }

        void UpdateObjects(const UpdateContext& context);

        [[nodiscard]] SceneSnapshot CaptureSnapshot() const;
        void RestoreSnapshot(const SceneSnapshot& snapshot);

    private:
        void RebuildBodyPartitions();
        [[nodiscard]] uint64_t ComputeStaticRenderSignature() const noexcept;

    private:
        std::string                        m_name;
        std::vector<std::shared_ptr<Base>> m_objects;
        std::vector<std::shared_ptr<Body>> m_bodies;
        std::vector<std::shared_ptr<Body>> m_staticBodies;
        std::vector<std::shared_ptr<Body>> m_dynamicBodies;
        std::vector<std::shared_ptr<Light>> m_lights;
        std::shared_ptr<Camera>            m_camera;
        std::shared_ptr<Character>         m_character;
        std::shared_ptr<Light>             m_sunLight;

        std::vector<Renderer::RenderItem>                    m_renderItems;
        mutable std::vector<Renderer::RenderItem>            m_cachedStaticRenderItems;
        mutable uint64_t                                     m_cachedStaticRenderSignature{ 0u };
        mutable bool                                         m_staticRenderCacheDirty{ true };
        mutable std::vector<Renderer::RenderItem>            m_cachedRenderItems;
        mutable std::vector<Renderer::GpuLight>              m_cachedGpuLights;
    };
}
