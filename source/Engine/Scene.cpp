// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Scene.h"
#include "SceneSerialiser.h"

#include <algorithm>
#include <bit>

namespace Sandbox3D::Engine
{
    Scene::Scene(std::string name)
        : m_name(std::move(name))
    {
    }

    void Scene::AddObject(std::shared_ptr<Base> object)
    {
        if (!object)
        {
            return;
        }

        m_objects.push_back(object);
        if (object->IsStatic())
        {
            m_staticRenderCacheDirty = true;
        }

        if (auto body = std::dynamic_pointer_cast<Body>(object))
        {
            if (std::find(m_bodies.begin(), m_bodies.end(), body) == m_bodies.end())
            {
                if (body->IsStatic())
                {
                    m_staticBodies.push_back(body);
                }
                else
                {
                    m_dynamicBodies.push_back(body);
                }
                m_bodies.push_back(std::move(body));
            }
        }
        if (auto light = std::dynamic_pointer_cast<Light>(object))
        {
            if (std::find(m_lights.begin(), m_lights.end(), light) == m_lights.end())
            {
                m_lights.push_back(std::move(light));
            }
        }
        if (auto star = std::dynamic_pointer_cast<Star>(object))
        {
            if (!m_star)
            {
                m_star = std::move(star);
            }
        }
    }

    void Scene::AddBody(std::shared_ptr<Body> body)
    {
        if (body)
        {
            AddObject(std::move(body));
        }
    }

    void Scene::AddLight(std::shared_ptr<Light> light)
    {
        if (light)
        {
            AddObject(std::move(light));
        }
    }

    void Scene::RemoveObject(std::string_view name)
    {
        std::erase_if(m_objects, [name](const std::shared_ptr<Base>& obj) {
            return obj && obj->GetName() == name;
        });
        std::erase_if(m_bodies, [name](const std::shared_ptr<Body>& body) {
            return body && body->GetName() == name;
        });
        RebuildBodyPartitions();
        m_staticRenderCacheDirty = true;
        std::erase_if(m_lights, [name](const std::shared_ptr<Light>& light) {
            return light && light->GetName() == name;
        });
        if (m_sunLight && m_sunLight->GetName() == name)
        {
            m_sunLight.reset();
        }
        if (m_star && m_star->GetName() == name)
        {
            m_star.reset();
        }
    }

    void Scene::RemoveObject(uint32_t id)
    {
        std::vector<uint32_t> idsToRemove;
        std::vector<std::shared_ptr<Base>> stack;
        if (auto root = FindObject(id))
        {
            stack.push_back(root);
            while (!stack.empty())
            {
                auto current = std::move(stack.back());
                stack.pop_back();
                idsToRemove.push_back(current->GetId());
                for (const auto& child : current->GetChildren())
                {
                    if (child)
                    {
                        stack.push_back(child);
                    }
                }
            }
            Base::SetParent(root, nullptr);
        }
        else
        {
            idsToRemove.push_back(id);
        }

        const auto shouldRemove = [&idsToRemove](uint32_t objectId) {
            return std::find(idsToRemove.begin(), idsToRemove.end(), objectId) != idsToRemove.end();
        };

        std::erase_if(m_objects, [&shouldRemove](const std::shared_ptr<Base>& obj) {
            return obj && shouldRemove(obj->GetId());
        });
        std::erase_if(m_bodies, [&shouldRemove](const std::shared_ptr<Body>& body) {
            return body && shouldRemove(body->GetId());
        });
        RebuildBodyPartitions();
        m_staticRenderCacheDirty = true;
        std::erase_if(m_lights, [&shouldRemove](const std::shared_ptr<Light>& light) {
            return light && shouldRemove(light->GetId());
        });
        if (m_sunLight && shouldRemove(m_sunLight->GetId()))
        {
            m_sunLight.reset();
        }
        if (m_star && shouldRemove(m_star->GetId()))
        {
            m_star.reset();
        }
    }

    void Scene::RemoveBody(std::string_view name)
    {
        RemoveObject(name);
    }

    void Scene::RemoveBody(uint32_t id)
    {
        RemoveObject(id);
    }

    void Scene::RemoveLight(std::string_view name)
    {
        RemoveObject(name);
    }

    void Scene::RemoveLight(uint32_t id)
    {
        RemoveObject(id);
    }

    std::shared_ptr<Base> Scene::FindObject(std::string_view name) const noexcept
    {
        for (const auto& obj : m_objects)
        {
            if (obj && obj->GetName() == name)
            {
                return obj;
            }
        }
        return nullptr;
    }

    std::shared_ptr<Base> Scene::FindObject(uint32_t id) const noexcept
    {
        for (const auto& obj : m_objects)
        {
            if (obj && obj->GetId() == id)
            {
                return obj;
            }
        }
        return nullptr;
    }

    std::shared_ptr<Body> Scene::FindBody(std::string_view name) const noexcept
    {
        for (const auto& body : m_bodies)
        {
            if (body && body->GetName() == name)
            {
                return body;
            }
        }
        return nullptr;
    }

    std::shared_ptr<Light> Scene::FindLight(std::string_view name) const noexcept
    {
        for (const auto& light : m_lights)
        {
            if (light && light->GetName() == name)
            {
                return light;
            }
        }
        return nullptr;
    }

    void Scene::AddRenderItem(Renderer::RenderItem item)
    {
        m_renderItems.push_back(std::move(item));
    }

    void Scene::AddRenderItem(AssetHandle<Renderer::Mesh> meshHandle, const Maths::Mat4x4D& worldMatrix, const std::string& name)
    {
        m_renderItems.push_back(Renderer::RenderItem{ meshHandle, worldMatrix, true, name });
    }

    void Scene::AddRenderItem(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Renderer::Material> materialHandle, const Maths::Mat4x4D& worldMatrix, const std::string& name)
    {
        m_renderItems.push_back(Renderer::RenderItem{ meshHandle, materialHandle, worldMatrix, true, name });
    }

    void Scene::AddRenderItem(std::shared_ptr<Renderer::Mesh> mesh, const Maths::Mat4x4D& worldMatrix, const std::string& name)
    {
        m_renderItems.push_back(Renderer::RenderItem{ std::move(mesh), worldMatrix, true, name });
    }

    void Scene::AddRenderItem(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Renderer::Material> material, const Maths::Mat4x4D& worldMatrix, const std::string& name)
    {
        m_renderItems.push_back(Renderer::RenderItem{ std::move(mesh), std::move(material), worldMatrix, true, name });
    }

    void Scene::RemoveRenderItem(std::string_view name)
    {
        std::erase_if(m_renderItems, [name](const Renderer::RenderItem& item) { return item.name == name; });
    }

    void Scene::ClearRenderItems() noexcept
    {
        m_renderItems.clear();
    }

    void Scene::CollectRenderItems(std::vector<Renderer::RenderItem>& outItems) const
    {
        // Refresh cached static entity render items only when static membership, visibility, or transform revisions change
        const uint64_t currentStaticSig = ComputeStaticRenderSignature();
        if (m_staticRenderCacheDirty || currentStaticSig != m_cachedStaticRenderSignature)
        {
            m_cachedStaticRenderItems.clear();
            for (const auto& obj : m_objects)
            {
                if (obj && obj->IsStatic() && obj->IsActive() && obj->IsRenderable() && obj->IsVisible())
                {
                    for (const auto& item : obj->GetRenderItems())
                    {
                        if (item.HasMesh() && item.isVisible)
                        {
                            m_cachedStaticRenderItems.push_back(item);
                        }
                    }
                }
            }
            m_cachedStaticRenderSignature = currentStaticSig;
            m_staticRenderCacheDirty = false;
        }

        outItems.insert(outItems.end(), m_cachedStaticRenderItems.begin(), m_cachedStaticRenderItems.end());

        // Collect dynamic entity render items
        for (const auto& obj : m_objects)
        {
            if (obj && !obj->IsStatic() && obj->IsActive() && obj->IsRenderable() && obj->IsVisible())
            {
                for (const auto& item : obj->GetRenderItems())
                {
                    if (item.HasMesh() && item.isVisible)
                    {
                        outItems.push_back(item);
                    }
                }
            }
        }

        for (const auto& item : m_renderItems)
        {
            if (item.HasMesh() && item.isVisible)
            {
                outItems.push_back(item);
            }
        }
    }

    std::span<const Renderer::RenderItem> Scene::GetRenderItems() const noexcept
    {
        m_cachedRenderItems.clear();
        CollectRenderItems(m_cachedRenderItems);
        return m_cachedRenderItems;
    }

    Renderer::StellarPhotometry Scene::EvaluateStellarPhotometry(const Maths::Vec3D& observerWorldPosition) const noexcept
    {
        if (m_star && m_star->IsActive() && m_star->IsVisible() && m_star->GetLuminosity() > 0.0)
        {
            return m_star->EvaluatePhotometry(observerWorldPosition);
        }

        return Renderer::StellarPhotometry{};
    }

    std::span<const Renderer::GpuLight> Scene::GetLightData(const Maths::Vec3D& cameraPosition) const noexcept
    {
        m_cachedGpuLights.clear();

        const bool hasActiveStar = m_star && m_star->IsActive() && m_star->IsVisible() && (m_star->GetLuminosity() > 0.0);
        if (!hasActiveStar)
        {
            for (const auto& light : m_lights)
            {
                if (light && light->IsActive() && light->IsVisible())
                {
                    if (m_cachedGpuLights.size() < Renderer::MaxLights)
                    {
                        m_cachedGpuLights.push_back(light->ToGpuLight(cameraPosition));
                    }
                }
            }
            return m_cachedGpuLights;
        }

        const Maths::Vec3D directionToStar = m_star->EvaluateDirectionToStar(cameraPosition);
        const Maths::Vec3 heliocentricLightRay(
            static_cast<float>(-directionToStar.x),
            static_cast<float>(-directionToStar.y),
            static_cast<float>(-directionToStar.z)
        );
        const Maths::Vec4& starChromaticity = m_star->GetChromaticityColour();

        bool hasAnyDirectionalLight  = false;
        const Light* primarySunLight = nullptr;

        if (const auto linkedSun = m_star->GetSunLight();
            linkedSun && linkedSun->GetLightType() == LightType::Directional)
        {
            hasAnyDirectionalLight = true;
            if (linkedSun->IsActive() && linkedSun->IsVisible())
            {
                primarySunLight = linkedSun.get();
            }
        }
        else if (m_sunLight && m_sunLight->GetLightType() == LightType::Directional)
        {
            hasAnyDirectionalLight = true;
            if (m_sunLight->IsActive() && m_sunLight->IsVisible())
            {
                primarySunLight = m_sunLight.get();
            }
        }

        for (const auto& light : m_lights)
        {
            if (light && light->GetLightType() == LightType::Directional)
            {
                hasAnyDirectionalLight = true;
                if (!primarySunLight && light->IsActive() && light->IsVisible())
                {
                    primarySunLight = light.get();
                }
            }
        }

        if (primarySunLight)
        {
            Renderer::GpuLight sunGpuLight = primarySunLight->ToGpuLight(cameraPosition);
            sunGpuLight.direction.x        = heliocentricLightRay.x;
            sunGpuLight.direction.y        = heliocentricLightRay.y;
            sunGpuLight.direction.z        = heliocentricLightRay.z;
            sunGpuLight.color.x            = starChromaticity.x;
            sunGpuLight.color.y            = starChromaticity.y;
            sunGpuLight.color.z            = starChromaticity.z;
            m_cachedGpuLights.push_back(sunGpuLight);
        }
        else if (!hasAnyDirectionalLight)
        {
            constexpr float defaultStellarLightIntensity = 1.30f;
            const uint32_t packedTypeAndChannels =
                (static_cast<uint32_t>(LightType::Directional) & 0xFu) | (LightChannel::All << 4u);

            Renderer::GpuLight implicitStarLight{};
            implicitStarLight.position    = Maths::Vec4(0.0f, 0.0f, 0.0f, 0.0f);
            implicitStarLight.direction   = Maths::Vec4(
                heliocentricLightRay.x,
                heliocentricLightRay.y,
                heliocentricLightRay.z,
                std::bit_cast<float>(packedTypeAndChannels)
            );
            implicitStarLight.color       = Maths::Vec4(
                starChromaticity.x,
                starChromaticity.y,
                starChromaticity.z,
                defaultStellarLightIntensity
            );
            implicitStarLight.attenuation = Maths::Vec4(1.0f, 0.0f, 0.0f, 0.0f);
            m_cachedGpuLights.push_back(implicitStarLight);
        }

        for (const auto& light : m_lights)
        {
            if (light && light.get() != primarySunLight && light->IsActive() && light->IsVisible())
            {
                if (m_cachedGpuLights.size() < Renderer::MaxLights)
                {
                    m_cachedGpuLights.push_back(light->ToGpuLight(cameraPosition));
                }
            }
        }

        return m_cachedGpuLights;
    }

    Renderer::RenderItem* Scene::FindRenderItem(std::string_view name) noexcept
    {
        for (auto& item : m_renderItems)
        {
            if (item.name == name)
            {
                return &item;
            }
        }
        return nullptr;
    }

    const Renderer::RenderItem* Scene::FindRenderItem(std::string_view name) const noexcept
    {
        for (const auto& item : m_renderItems)
        {
            if (item.name == name)
            {
                return &item;
            }
        }
        return nullptr;
    }

    void Scene::EvaluateBodyOrbit(Body& body, double epochSeconds)
    {
        if (OrbitState* orbit = body.GetOrbitStateMutable())
        {
            orbit->stateDirty = true;
            PropagateOrbitRecursive(body, epochSeconds, 0u);
        }
    }

    void Scene::EvaluateAllOrbits(double epochSeconds)
    {
        m_orbitalEpochSeconds = epochSeconds;
        for (const auto& body : m_bodies)
        {
            if (body)
            {
                if (OrbitState* orbit = body->GetOrbitStateMutable(); orbit && orbit->enabled)
                {
                    orbit->stateDirty = true;
                }
            }
        }

        for (const auto& body : m_bodies)
        {
            if (body && body->IsActive())
            {
                PropagateOrbitRecursive(*body, epochSeconds, 0u);
            }
        }
    }

    void Scene::PropagateOrbitRecursive(Body& body, double epochSeconds, uint32_t depth)
    {
        constexpr uint32_t maxOrbitalHierarchyDepth = 16u;
        if (depth > maxOrbitalHierarchyDepth)
        {
            return;
        }

        OrbitState* orbit = body.GetOrbitStateMutable();
        if (!orbit || !orbit->enabled)
        {
            return;
        }

        std::shared_ptr<Base> gravParent = orbit->parentBody.lock();
        if (!gravParent && orbit->parentBodyId != 0u && orbit->parentBodyId != body.GetId())
        {
            gravParent        = FindObject(orbit->parentBodyId);
            orbit->parentBody = gravParent;
        }

        if (!gravParent && orbit->parentBodyId == 0u && body.HasParent())
        {
            if (auto sceneParent = body.GetParent();
                sceneParent && dynamic_cast<const CelestialBody*>(sceneParent.get()) != nullptr)
            {
                gravParent          = std::move(sceneParent);
                orbit->parentBody   = gravParent;
                orbit->parentBodyId = gravParent->GetId();
            }
        }

        // Ensure gravitational parent's Keplerian state is evaluated at epochSeconds before child adds parent pose
        if (gravParent && gravParent.get() != &body)
        {
            if (auto* parentBody = dynamic_cast<Body*>(gravParent.get()))
            {
                if (parentBody->IsActive() && parentBody->HasOrbitState())
                {
                    PropagateOrbitRecursive(*parentBody, epochSeconds, depth + 1u);
                }
            }
        }

        if (!orbit->stateDirty && !orbit->elementsDirty && orbit->lastEvaluatedEpoch == epochSeconds)
        {
            return;
        }

        if (orbit->elements.centralMu <= 0.0 && gravParent)
        {
            if (const auto* parentCelestial = dynamic_cast<const CelestialBody*>(gravParent.get()))
            {
                orbit->elements.centralMu = parentCelestial->GetGravitationalParameter();
            }
        }

        if (orbit->elements.centralMu <= 0.0)
        {
            return;
        }

        if (orbit->elementsDirty)
        {
            if (!orbit->stateDirty && !orbit->state.Position().IsZero())
            {
                orbit->elements = Maths::KeplerianOrbitD::FromStateVector(
                    orbit->state,
                    orbit->elements.centralMu,
                    orbit->lastEvaluatedEpoch
                );
            }
            orbit->cachedPerifocalMatrix = orbit->elements.GetPerifocalToInertialMatrix();
            orbit->elementsDirty         = false;
        }

        orbit->state              = orbit->elements.EvaluateAtTime(epochSeconds);
        orbit->lastEvaluatedEpoch = epochSeconds;
        orbit->stateDirty         = false;

        const Maths::Vec3D parentPos = gravParent ? gravParent->GetPosition() : Maths::Vec3D::Zero();
        const Maths::Vec3D parentVel = gravParent ? gravParent->GetFrameLinearVelocity() : Maths::Vec3D::Zero();
        body.SetPosition(parentPos + orbit->state.position);
        body.SetVelocity(parentVel + orbit->state.velocity);
    }

    void Scene::UpdateObjects(const UpdateContext& context)
    {
        if (context.deltaTime > 0.0f)
        {
            m_orbitalEpochSeconds += static_cast<double>(context.deltaTime) * m_orbitalTimeScale;
        }

        const double currentEpoch = m_orbitalEpochSeconds;

        // Update hierarchy top-down (root entities before children) so parented local reference frames never lag by one tick
        const auto updateSubtree = [&context, currentEpoch, this](auto& self, const std::shared_ptr<Base>& node) -> void
        {
            if (!node)
            {
                return;
            }

            if (node->IsActive() && !node->IsStatic())
            {
                if (auto* body = dynamic_cast<Body*>(node.get()); body && body->HasOrbitState())
                {
                    PropagateOrbitRecursive(*body, currentEpoch, 0u);
                }
                node->Update(context);
            }

            for (const auto& child : node->GetChildren())
            {
                self(self, child);
            }
        };

        for (const auto& object : m_objects)
        {
            if (object && !object->HasParent())
            {
                updateSubtree(updateSubtree, object);
            }
        }
    }

    SceneSnapshot Scene::CaptureSnapshot() const
    {
        SceneSnapshot snapshot;
        snapshot.name        = m_name;
        snapshot.objects     = m_objects;
        snapshot.bodies      = m_bodies;
        snapshot.lights      = m_lights;
        snapshot.camera      = m_camera;
        snapshot.character   = m_character;
        snapshot.sunLight            = m_sunLight;
        snapshot.star                = m_star;
        snapshot.orbitalEpochSeconds = m_orbitalEpochSeconds;
        snapshot.orbitalTimeScale    = m_orbitalTimeScale;
        snapshot.renderItems         = m_renderItems;

        snapshot.objectSnapshots.reserve(m_objects.size());
        for (const auto& obj : m_objects)
        {
            if (!obj)
            {
                continue;
            }

            ObjectSnapshot entry;
            entry.object      = obj;
            entry.name        = obj->GetName();
            entry.isActive    = obj->IsActive();
            entry.isVisible   = obj->IsVisible();
            entry.worldMatrix = obj->GetWorldMatrix();
            entry.localMatrix = obj->GetLocalMatrix();
            entry.parent      = obj->GetParent();

            if (const auto* body = dynamic_cast<const Body*>(obj.get()))
            {
                entry.hasBody        = true;
                entry.meshHandle     = body->GetMeshHandle();
                entry.materialHandle = body->GetMaterialHandle();
                entry.mesh           = body->GetCustomMesh();
                entry.collider       = body->GetCollider();
                entry.material       = body->GetCustomMaterial();
                entry.lightChannels  = body->GetLightChannels();
                entry.velocity       = body->GetVelocity();
                entry.isGrounded     = body->IsGrounded();
                entry.orbitState     = body->GetOrbitState();
            }

            if (const auto* rigidBody = dynamic_cast<const RigidBody*>(obj.get()))
            {
                entry.hasRigidBody       = true;
                entry.mass               = rigidBody->GetMass();
                entry.localInertiaTensor = rigidBody->GetLocalInertiaTensor();
                entry.centerOfMassOffset = rigidBody->GetCenterOfMassOffset();
                entry.angularVelocity    = rigidBody->GetAngularVelocity();
                entry.linearDamping      = rigidBody->GetLinearDamping();
                entry.angularDamping     = rigidBody->GetAngularDamping();
                entry.isKinematic              = rigidBody->IsKinematic();
                entry.lockRotation             = rigidBody->IsRotationLocked();
                entry.autoComputeInertia       = rigidBody->IsAutoComputeInertiaEnabled();
                entry.useLocalReferenceFrame   = rigidBody->UsesLocalReferenceFrame();
                entry.applyInertialFrameForces = rigidBody->AppliesInertialFrameForces();
                entry.localLinearVelocity      = rigidBody->GetLocalLinearVelocity();
                entry.localAngularVelocity     = rigidBody->GetLocalAngularVelocity();
            }

            if (const auto* character = dynamic_cast<const Character*>(obj.get()))
            {
                entry.hasCharacter    = true;
                entry.headPivotHeight = character->GetHeadPivotHeight();
                entry.eyeDistance     = character->GetEyeDistance();
                entry.eyeOffset       = character->GetEyeOffset();
                entry.yaw             = character->GetYaw();
                entry.pitch           = character->GetPitch();
            }

            if (const auto* camera = dynamic_cast<const Camera*>(obj.get()))
            {
                entry.hasCamera     = true;
                entry.isPerspective = camera->IsPerspective();
                entry.fovY          = camera->GetFovY();
                entry.aspectRatio   = camera->GetAspectRatio();
                entry.nearZ         = camera->GetNearZ();
                entry.farZ          = camera->GetFarZ();
                entry.orthoWidth    = camera->GetOrthoWidth();
                entry.orthoHeight   = camera->GetOrthoHeight();
                entry.cameraTarget  = camera->GetTarget();
                entry.cameraUp      = camera->GetUp();
            }

            if (const auto* light = dynamic_cast<const Light*>(obj.get()))
            {
                entry.hasLight          = true;
                entry.lightType         = light->GetLightType();
                entry.lightChannelMask  = light->GetChannels();
                entry.lightColor        = light->GetColor();
                entry.lightAmbient      = light->GetAmbient();
                entry.lightAttenuation  = light->GetAttenuation();
                entry.colourTemperature = light->GetColourTemperature();
                entry.intensity         = light->GetIntensity();
                entry.range             = light->GetRange();
                entry.innerSpotAngle    = light->GetInnerSpotAngle();
                entry.outerSpotAngle    = light->GetOuterSpotAngle();
            }

            if (const auto* celestial = dynamic_cast<const CelestialBody*>(obj.get()))
            {
                entry.hasCelestialBody              = true;
                entry.gravitationalParameter        = celestial->GetGravitationalParameter();
                entry.meanRadius                    = celestial->GetMeanRadius();
                entry.axialTiltRadians              = celestial->GetAxialTilt();
                entry.siderealRotationPeriodSeconds = celestial->GetSiderealRotationPeriod();
                entry.primeMeridianAtEpochRadians   = celestial->GetPrimeMeridianAtEpoch();
                entry.rotationPhaseRadians          = celestial->GetRotationPhase();
                entry.sphereOfInfluenceOverride     = celestial->GetSphereOfInfluenceOverride();
                entry.axialRotationEnabled          = celestial->IsAxialRotationEnabled();
                entry.hasSphereOfInfluenceOverride  = celestial->HasSphereOfInfluenceOverride();
            }

            if (const auto* star = dynamic_cast<const Star*>(obj.get()))
            {
                entry.hasStar                    = true;
                entry.luminosityWatts            = star->GetLuminosity();
                entry.effectiveTemperatureKelvin = star->GetEffectiveTemperature();
                entry.starSunLight               = star->GetSunLight();
            }

            if (const auto* planetoid = dynamic_cast<const Planetoid*>(obj.get()))
            {
                entry.hasPlanetoid      = true;
                entry.triaxialRadii     = planetoid->GetTriaxialRadii();
                entry.surfaceSeed       = planetoid->GetSurfaceSeed();
                entry.geometricAlbedo   = planetoid->GetGeometricAlbedo();
                entry.bondAlbedo        = planetoid->GetBondAlbedo();
                entry.surfaceTintColour = planetoid->GetSurfaceTintColour();
                entry.atmosphere        = planetoid->GetAtmosphere();
                entry.planetoidSurface  = planetoid->GetSurface();
            }

            snapshot.objectSnapshots.push_back(std::move(entry));
        }

        return snapshot;
    }

    void Scene::RestoreSnapshot(const SceneSnapshot& snapshot)
    {
        m_name        = snapshot.name;
        m_objects     = snapshot.objects;
        m_bodies      = snapshot.bodies;
        m_lights      = snapshot.lights;
        m_camera      = snapshot.camera;
        m_character   = snapshot.character;
        m_sunLight            = snapshot.sunLight;
        m_star                = snapshot.star;
        m_orbitalEpochSeconds = snapshot.orbitalEpochSeconds;
        m_orbitalTimeScale    = snapshot.orbitalTimeScale;
        m_renderItems         = snapshot.renderItems;

        // Clear parent/child links on restored objects before re-establishing the pre-play hierarchy
        for (const auto& entry : snapshot.objectSnapshots)
        {
            if (!entry.object)
            {
                continue;
            }
            Base::SetParent(entry.object, nullptr);
            const auto childrenSpan = entry.object->GetChildren();
            const std::vector<std::shared_ptr<Base>> existingChildren(childrenSpan.begin(), childrenSpan.end());
            for (const auto& child : existingChildren)
            {
                Base::SetParent(child, nullptr);
            }
        }

        // Re-establish saved parent-child hierarchy first so local transforms and local velocities restore in context
        for (const auto& entry : snapshot.objectSnapshots)
        {
            if (entry.object)
            {
                Base::SetParent(entry.object, entry.parent.lock(), false);
            }
        }

        // Restore root world transforms and child local transforms before applying kinematic and component properties
        for (const auto& entry : snapshot.objectSnapshots)
        {
            if (!entry.object)
            {
                continue;
            }

            if (entry.object->HasParent())
            {
                entry.object->SetLocalMatrix(entry.localMatrix);
            }
            else
            {
                entry.object->SetWorldMatrix(entry.worldMatrix);
            }
        }

        for (const auto& entry : snapshot.objectSnapshots)
        {
            if (!entry.object)
            {
                continue;
            }

            entry.object->SetName(entry.name);
            entry.object->SetActive(entry.isActive);
            entry.object->SetVisible(entry.isVisible);

            if (entry.hasBody)
            {
                if (auto* body = dynamic_cast<Body*>(entry.object.get()))
                {
                    if (entry.meshHandle.IsValid())
                    {
                        body->SetMesh(entry.meshHandle);
                    }
                    else
                    {
                        body->SetMesh(entry.mesh);
                    }

                    body->SetCollider(entry.collider);

                    if (entry.materialHandle.IsValid())
                    {
                        body->SetMaterial(entry.materialHandle);
                    }
                    else if (entry.material)
                    {
                        body->SetMaterial(entry.material);
                    }
                    else
                    {
                        body->SetMaterial(AssetHandle<Material>::Invalid());
                    }

                    body->SetLightChannels(entry.lightChannels);
                    body->SetVelocity(entry.velocity);
                    body->SetGrounded(entry.isGrounded);
                    if (entry.orbitState.has_value())
                    {
                        body->SetOrbitState(*entry.orbitState);
                    }
                    else
                    {
                        body->ClearOrbitState();
                    }
                }
            }

            if (entry.hasRigidBody)
            {
                if (auto* rigidBody = dynamic_cast<RigidBody*>(entry.object.get()))
                {
                    rigidBody->ClearAccumulators();
                    rigidBody->SetMass(entry.mass);
                    if (entry.autoComputeInertia)
                    {
                        rigidBody->SetAutoComputeInertia(true);
                    }
                    else
                    {
                        rigidBody->SetLocalInertiaTensor(entry.localInertiaTensor);
                    }
                    rigidBody->SetCenterOfMassOffset(entry.centerOfMassOffset);
                    rigidBody->SetLinearDamping(entry.linearDamping);
                    rigidBody->SetAngularDamping(entry.angularDamping);
                    rigidBody->SetKinematic(entry.isKinematic);
                    rigidBody->SetLockRotation(entry.lockRotation);
                    rigidBody->SetUseLocalReferenceFrame(entry.useLocalReferenceFrame);
                    rigidBody->SetApplyInertialFrameForces(entry.applyInertialFrameForces);

                    if (rigidBody->IsOperatingInLocalFrame())
                    {
                        rigidBody->SetLocalLinearVelocity(entry.localLinearVelocity);
                        rigidBody->SetLocalAngularVelocity(entry.localAngularVelocity);
                    }
                    else
                    {
                        rigidBody->SetVelocity(entry.velocity);
                        rigidBody->SetAngularVelocity(entry.angularVelocity);
                    }
                }
            }

            if (entry.hasCharacter)
            {
                if (auto* character = dynamic_cast<Character*>(entry.object.get()))
                {
                    character->SetHeadPivotHeight(entry.headPivotHeight);
                    character->SetEyeDistance(entry.eyeDistance);
                    character->SetEyeOffset(entry.eyeOffset);
                    character->SetOrientation(entry.yaw, entry.pitch);
                    if (character->HasParent())
                    {
                        character->SetLocalMatrix(entry.localMatrix);
                    }
                    else
                    {
                        character->SetWorldMatrix(entry.worldMatrix);
                    }
                }
            }

            if (entry.hasCamera)
            {
                if (auto* camera = dynamic_cast<Camera*>(entry.object.get()))
                {
                    if (entry.isPerspective)
                    {
                        camera->SetPerspective(entry.fovY, entry.aspectRatio, entry.nearZ, entry.farZ);
                    }
                    else
                    {
                        camera->SetOrthographic(entry.orthoWidth, entry.orthoHeight, entry.nearZ, entry.farZ);
                    }
                    camera->SetLookAt(entry.worldMatrix.GetTranslation(), entry.cameraTarget, entry.cameraUp);
                }
            }

            if (entry.hasLight)
            {
                if (auto* light = dynamic_cast<Light*>(entry.object.get()))
                {
                    light->SetLightType(entry.lightType);
                    light->SetChannels(entry.lightChannelMask);
                    light->SetColourTemperature(entry.colourTemperature);
                    light->SetColor(entry.lightColor);
                    light->SetAmbient(entry.lightAmbient);
                    light->SetAttenuation(entry.lightAttenuation.x, entry.lightAttenuation.y, entry.lightAttenuation.z);
                    light->SetIntensity(entry.intensity);
                    light->SetRange(entry.range);
                    light->SetSpotAngles(entry.innerSpotAngle, entry.outerSpotAngle);
                }
            }

            if (entry.hasCelestialBody)
            {
                if (auto* celestial = dynamic_cast<CelestialBody*>(entry.object.get()))
                {
                    celestial->SetGravitationalParameter(entry.gravitationalParameter);
                    celestial->SetMeanRadius(entry.meanRadius);
                    celestial->SetSiderealRotationPeriod(entry.siderealRotationPeriodSeconds);
                    celestial->SetPrimeMeridianAtEpoch(entry.primeMeridianAtEpochRadians);
                    celestial->SetAxialRotationEnabled(entry.axialRotationEnabled);
                    if (entry.hasSphereOfInfluenceOverride)
                    {
                        celestial->SetSphereOfInfluenceRadius(entry.sphereOfInfluenceOverride);
                    }
                    else
                    {
                        celestial->ClearSphereOfInfluenceOverride();
                    }
                    celestial->SetAxialTilt(entry.axialTiltRadians);
                    celestial->SetRotationPhase(entry.rotationPhaseRadians);
                }
            }

            if (entry.hasStar)
            {
                if (auto* star = dynamic_cast<Star*>(entry.object.get()))
                {
                    star->SetLuminosity(entry.luminosityWatts);
                    star->SetEffectiveTemperature(entry.effectiveTemperatureKelvin);
                    star->SetSunLight(entry.starSunLight.lock());
                }
            }

            if (entry.hasPlanetoid)
            {
                if (auto* planetoid = dynamic_cast<Planetoid*>(entry.object.get()))
                {
                    planetoid->SetTriaxialRadii(entry.triaxialRadii, entry.meanRadius);
                    planetoid->SetSurfaceSeed(entry.surfaceSeed);
                    planetoid->SetGeometricAlbedo(entry.geometricAlbedo);
                    planetoid->SetBondAlbedo(entry.bondAlbedo);
                    planetoid->SetSurfaceTintColour(entry.surfaceTintColour);
                    if (entry.atmosphere.has_value())
                    {
                        planetoid->SetAtmosphere(*entry.atmosphere);
                    }
                    else
                    {
                        planetoid->ClearAtmosphere();
                    }
                    planetoid->SetSurface(entry.planetoidSurface);
                }
            }
        }

        RebuildBodyPartitions();
        m_staticRenderCacheDirty = true;
    }

    std::vector<std::byte> Scene::SerialiseToBinary() const
    {
        return SceneSerialiser::SerialiseToBinary(*this);
    }

    bool Scene::DeserialiseFromBinary(std::span<const std::byte> bytes)
    {
        return SceneSerialiser::DeserialiseFromBinary(*this, bytes);
    }

    bool Scene::SaveToFile(const std::filesystem::path& filePath) const
    {
        return SceneSerialiser::SaveToFile(*this, filePath);
    }

    bool Scene::LoadFromFile(const std::filesystem::path& filePath)
    {
        return SceneSerialiser::LoadFromFile(*this, filePath);
    }

    bool Scene::LoadFromAsset(std::string_view logicalScenePath)
    {
        return SceneSerialiser::LoadFromAsset(*this, logicalScenePath);
    }

    void Scene::RebuildBodyPartitions()
    {
        m_staticBodies.clear();
        m_dynamicBodies.clear();
        for (const auto& body : m_bodies)
        {
            if (!body)
            {
                continue;
            }
            if (body->IsStatic())
            {
                m_staticBodies.push_back(body);
            }
            else
            {
                m_dynamicBodies.push_back(body);
            }
        }
    }

    uint64_t Scene::ComputeStaticRenderSignature() const noexcept
    {
        constexpr uint64_t fnvOffsetBasis = 14695981039346656037ull;
        constexpr uint64_t fnvPrime       = 1099511628211ull;

        uint64_t hash = fnvOffsetBasis;
        for (const auto& obj : m_objects)
        {
            if (!obj || !obj->IsStatic())
            {
                continue;
            }

            hash = (hash ^ static_cast<uint64_t>(obj->GetId())) * fnvPrime;
            const uint64_t stateFlags = (obj->IsActive() ? 1ull : 0ull)
                                      | (obj->IsVisible() ? 2ull : 0ull)
                                      | (obj->IsRenderable() ? 4ull : 0ull);
            hash = (hash ^ stateFlags) * fnvPrime;

            if (const auto* staticBody = dynamic_cast<const StaticBody*>(obj.get()))
            {
                hash = (hash ^ staticBody->GetStaticStateRevision()) * fnvPrime;
            }
        }
        return hash;
    }
}
