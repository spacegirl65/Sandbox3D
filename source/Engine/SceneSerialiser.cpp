// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "SceneSerialiser.h"
#include "Assets.h"
#include "MappedFile.h"
#include "Scene.h"

#include <cstring>
#include <fstream>
#include <unordered_map>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr uint32_t MaxSerialisedSceneObjects = 262144u;
        constexpr uint32_t MaxSerialisedNameBytes    = 4096u;

        enum ObjectBaseFlags : uint32_t
        {
            ObjFlagActive  = 1u << 0u,
            ObjFlagVisible = 1u << 1u
        };

        enum RigidBodyRecordFlags : uint32_t
        {
            RbFlagKinematic           = 1u << 0u,
            RbFlagLockRotation        = 1u << 1u,
            RbFlagAutoComputeInertia  = 1u << 2u,
            RbFlagUseLocalFrame       = 1u << 3u,
            RbFlagApplyInertialForces = 1u << 4u
        };

        enum CelestialRecordFlags : uint32_t
        {
            CbFlagAxialRotationEnabled = 1u << 0u,
            CbFlagHasSoiOverride       = 1u << 1u
        };

        enum OrbitRecordFlags : uint32_t
        {
            OrbitFlagEnabled       = 1u << 0u,
            OrbitFlagElementsDirty = 1u << 1u,
            OrbitFlagStateDirty    = 1u << 2u
        };

#pragma pack(push, 1)
        struct ObjectRecordPreamble
        {
            uint32_t entityKind{ 0u };
            uint32_t serializedId{ 0u };
            uint32_t parentSerializedId{ 0u };
            uint32_t baseFlags{ 0u };
            uint32_t componentMask{ 0u };
            uint32_t nameLength{ 0u };
            double   localMatrix[16]{};
            double   worldMatrix[16]{};
        };

        struct BodyRecordBlock
        {
            uint64_t meshAssetId{ 0ull };
            uint64_t materialAssetId{ 0ull };
            uint32_t lightChannels{ LightChannel::Default };
            uint32_t isGrounded{ 0u };
            double   velocity[3]{};
            uint32_t colliderKind{ 0u };
            uint32_t reserved{ 0u };
            double   colliderOffset[3]{};
            double   colliderParams[3]{};
        };

        struct OrbitRecordBlock
        {
            uint32_t parentSerializedId{ 0u };
            uint32_t flags{ 0u };
            double   semiMajorAxis{ 1.0 };
            double   eccentricity{ 0.0 };
            double   inclination{ 0.0 };
            double   longitudeOfAscendingNode{ 0.0 };
            double   argumentOfPeriapsis{ 0.0 };
            double   periapsisEpoch{ 0.0 };
            double   centralMu{ 1.0 };
            double   semiLatusRectumOverride{ 0.0 };
            double   statePosition[3]{};
            double   stateVelocity[3]{};
            double   lastEvaluatedEpoch{ 0.0 };
        };

        struct RigidBodyRecordBlock
        {
            double   mass{ RigidBody::DefaultMassKg };
            double   localInertiaTensor[9]{};
            double   centerOfMassOffset[3]{};
            double   angularVelocity[3]{};
            double   localLinearVelocity[3]{};
            double   localAngularVelocity[3]{};
            double   linearDamping{ 0.0 };
            double   angularDamping{ 0.0 };
            uint32_t flags{ 0u };
            uint32_t reserved{ 0u };
        };

        struct CharacterRecordBlock
        {
            double headPivotHeight{ 0.0 };
            double eyeDistance{ 0.0 };
            double eyeOffset[3]{};
            double yaw{ 0.0 };
            double pitch{ 0.0 };
        };

        struct CelestialBodyRecordBlock
        {
            double   gravitationalParameter{ 0.0 };
            double   meanRadius{ CelestialBody::DefaultMeanRadiusMetres };
            double   axialTiltRadians{ 0.0 };
            double   siderealRotationPeriodSeconds{ 0.0 };
            double   primeMeridianAtEpochRadians{ 0.0 };
            double   rotationPhaseRadians{ 0.0 };
            double   sphereOfInfluenceOverride{ 0.0 };
            uint32_t flags{ 0u };
            uint32_t reserved{ 0u };
        };

        struct StarRecordBlock
        {
            double   luminosityWatts{ 0.0 };
            double   effectiveTemperatureKelvin{ 0.0 };
            uint32_t sunLightSerializedId{ 0u };
            uint32_t reserved{ 0u };
        };

        struct PlanetoidRecordBlock
        {
            double   triaxialRadii[3]{};
            uint64_t surfaceSeed{ 0ull };
            double   geometricAlbedo{ 0.0 };
            double   bondAlbedo{ 0.0 };
            float    surfaceTintColour[3]{};
            uint32_t hasAtmosphere{ 0u };
            float    rayleighParams[4]{};
            float    mieParams[4]{};
            float    ozoneParams[4]{};
            float    planetParams[4]{};
        };

        struct CameraRecordBlock
        {
            uint32_t isPerspective{ 1u };
            float    fovY{ 0.0f };
            float    aspectRatio{ 1.0f };
            float    nearZ{ 0.1f };
            float    farZ{ 1000.0f };
            float    orthoWidth{ 16.0f };
            float    orthoHeight{ 9.0f };
            uint32_t reserved{ 0u };
            double   target[3]{};
            double   up[3]{};
        };

        struct LightRecordBlock
        {
            uint32_t lightType{ 0u };
            uint32_t channelMask{ LightChannel::All };
            float    color[4]{};
            float    ambient[4]{};
            float    attenuation[4]{};
            float    colourTemperature{ 6500.0f };
            float    intensity{ 1.0f };
            float    range{ 100.0f };
            float    innerSpotAngle{ 0.5f };
            float    outerSpotAngle{ 0.7f };
            uint32_t reserved{ 0u };
        };
#pragma pack(pop)

        class ByteWriter final
        {
        public:
            template<typename T>
            void WritePod(const T& pod)
            {
                const size_t offset = m_buffer.size();
                m_buffer.resize(offset + sizeof(T));
                std::memcpy(m_buffer.data() + offset, &pod, sizeof(T));
            }

            void WriteBytes(const void* data, size_t count)
            {
                if (count == 0)
                {
                    return;
                }
                const size_t offset = m_buffer.size();
                m_buffer.resize(offset + count);
                std::memcpy(m_buffer.data() + offset, data, count);
            }

            [[nodiscard]] std::vector<std::byte> Take() noexcept
            {
                return std::move(m_buffer);
            }

        private:
            std::vector<std::byte> m_buffer;
        };

        class ByteReader final
        {
        public:
            explicit ByteReader(std::span<const std::byte> bytes) noexcept
                : m_bytes(bytes)
            {
            }

            template<typename T>
            [[nodiscard]] bool ReadPod(T& outPod) noexcept
            {
                if (m_offset + sizeof(T) > m_bytes.size())
                {
                    return false;
                }
                std::memcpy(&outPod, m_bytes.data() + m_offset, sizeof(T));
                m_offset += sizeof(T);
                return true;
            }

            [[nodiscard]] bool ReadString(uint32_t length, std::string& outStr)
            {
                if (length > MaxSerialisedNameBytes || m_offset + length > m_bytes.size())
                {
                    return false;
                }
                outStr.assign(reinterpret_cast<const char*>(m_bytes.data() + m_offset), length);
                m_offset += length;
                return true;
            }

        private:
            std::span<const std::byte> m_bytes;
            size_t                     m_offset{ 0 };
        };

        void PackMat4x4D(const Maths::Mat4x4D& mat, double (&outArray)[16]) noexcept
        {
            for (size_t row = 0; row < 4; ++row)
            {
                for (size_t col = 0; col < 4; ++col)
                {
                    outArray[row * 4 + col] = mat.m[row][col];
                }
            }
        }

        [[nodiscard]] Maths::Mat4x4D UnpackMat4x4D(const double (&inArray)[16]) noexcept
        {
            Maths::Mat4x4D mat{};
            for (size_t row = 0; row < 4; ++row)
            {
                for (size_t col = 0; col < 4; ++col)
                {
                    mat.m[row][col] = inArray[row * 4 + col];
                }
            }
            return mat;
        }

        [[nodiscard]] SceneEntityKind ClassifySceneEntity(const Base& object) noexcept
        {
            if (dynamic_cast<const Planetoid*>(&object) != nullptr)     return SceneEntityKind::Planetoid;
            if (dynamic_cast<const Star*>(&object) != nullptr)          return SceneEntityKind::Star;
            if (dynamic_cast<const CelestialBody*>(&object) != nullptr) return SceneEntityKind::CelestialBody;
            if (dynamic_cast<const Character*>(&object) != nullptr)     return SceneEntityKind::Character;
            if (dynamic_cast<const RigidBody*>(&object) != nullptr)     return SceneEntityKind::RigidBody;
            if (dynamic_cast<const StaticBody*>(&object) != nullptr)    return SceneEntityKind::StaticBody;
            if (dynamic_cast<const Body*>(&object) != nullptr)          return SceneEntityKind::Body;
            if (dynamic_cast<const Camera*>(&object) != nullptr)        return SceneEntityKind::Camera;
            if (dynamic_cast<const Light*>(&object) != nullptr)         return SceneEntityKind::Light;
            return SceneEntityKind::Base;
        }
    }

    std::vector<std::byte> SceneSerialiser::SerialiseToBinary(const Scene& scene)
    {
        std::vector<const Base*> validObjects;
        validObjects.reserve(scene.GetObjects().size());
        for (const auto& obj : scene.GetObjects())
        {
            if (obj)
            {
                validObjects.push_back(obj.get());
            }
        }

        SceneBinaryHeader header{};
        header.objectCount           = static_cast<uint32_t>(validObjects.size());
        header.sceneNameLength       = static_cast<uint32_t>(std::min<size_t>(scene.GetName().size(), MaxSerialisedNameBytes));
        header.orbitalEpochSeconds   = scene.GetOrbitalEpoch();
        header.orbitalTimeScale      = scene.GetOrbitalTimeScale();
        header.cameraSerializedId    = scene.GetCamera() ? scene.GetCamera()->GetId() : 0u;
        header.characterSerializedId = scene.GetCharacter() ? scene.GetCharacter()->GetId() : 0u;
        header.sunLightSerializedId  = scene.GetSunLight() ? scene.GetSunLight()->GetId() : 0u;
        header.starSerializedId      = scene.GetStar() ? scene.GetStar()->GetId() : 0u;

        ByteWriter writer;
        writer.WritePod(header);
        writer.WriteBytes(scene.GetName().data(), header.sceneNameLength);

        for (const Base* obj : validObjects)
        {
            const auto* body      = dynamic_cast<const Body*>(obj);
            const auto* rigid     = dynamic_cast<const RigidBody*>(obj);
            const auto* character = dynamic_cast<const Character*>(obj);
            const auto* celestial = dynamic_cast<const CelestialBody*>(obj);
            const auto* star      = dynamic_cast<const Star*>(obj);
            const auto* planetoid = dynamic_cast<const Planetoid*>(obj);
            const auto* camera    = dynamic_cast<const Camera*>(obj);
            const auto* light     = dynamic_cast<const Light*>(obj);

            uint32_t componentMask = 0u;
            if (body)                               componentMask |= static_cast<uint32_t>(SceneComponentFlags::Body);
            if (body && body->HasOrbitState())      componentMask |= static_cast<uint32_t>(SceneComponentFlags::OrbitState);
            if (rigid)                              componentMask |= static_cast<uint32_t>(SceneComponentFlags::RigidBody);
            if (character)                          componentMask |= static_cast<uint32_t>(SceneComponentFlags::Character);
            if (celestial)                          componentMask |= static_cast<uint32_t>(SceneComponentFlags::CelestialBody);
            if (star)                               componentMask |= static_cast<uint32_t>(SceneComponentFlags::Star);
            if (planetoid)                          componentMask |= static_cast<uint32_t>(SceneComponentFlags::Planetoid);
            if (camera)                             componentMask |= static_cast<uint32_t>(SceneComponentFlags::Camera);
            if (light)                              componentMask |= static_cast<uint32_t>(SceneComponentFlags::Light);

            ObjectRecordPreamble preamble{};
            preamble.entityKind         = static_cast<uint32_t>(ClassifySceneEntity(*obj));
            preamble.serializedId       = obj->GetId();
            preamble.parentSerializedId = obj->GetParentRaw() ? obj->GetParentRaw()->GetId() : 0u;
            preamble.baseFlags          = (obj->IsActive() ? ObjFlagActive : 0u)
                                        | (obj->IsVisible() ? ObjFlagVisible : 0u);
            preamble.componentMask      = componentMask;
            preamble.nameLength         = static_cast<uint32_t>(std::min<size_t>(obj->GetName().size(), MaxSerialisedNameBytes));
            PackMat4x4D(obj->GetLocalMatrix(), preamble.localMatrix);
            PackMat4x4D(obj->GetWorldMatrix(), preamble.worldMatrix);

            writer.WritePod(preamble);
            writer.WriteBytes(obj->GetName().data(), preamble.nameLength);

            if (body)
            {
                BodyRecordBlock block{};
                if (Assets::IsInitialised())
                {
                    if (body->GetMeshHandle().IsValid())
                    {
                        block.meshAssetId = Assets::GetId(body->GetMeshHandle()).Value();
                    }
                    if (body->GetMaterialHandle().IsValid())
                    {
                        block.materialAssetId = Assets::GetId(body->GetMaterialHandle()).Value();
                    }
                }
                block.lightChannels = body->GetLightChannels();
                block.isGrounded    = body->IsGrounded() ? 1u : 0u;
                const Maths::Vec3D vel = body->GetVelocity();
                block.velocity[0] = vel.x;
                block.velocity[1] = vel.y;
                block.velocity[2] = vel.z;

                if (const auto collider = body->GetCollider())
                {
                    const Maths::Vec3D offset = collider->GetOffset();
                    block.colliderOffset[0] = offset.x;
                    block.colliderOffset[1] = offset.y;
                    block.colliderOffset[2] = offset.z;

                    if (const auto* box = collider->As<BoxCollider>())
                    {
                        block.colliderKind = static_cast<uint32_t>(SceneColliderKind::Box);
                        const Maths::Vec3D ext = box->GetHalfExtents();
                        block.colliderParams[0] = ext.x;
                        block.colliderParams[1] = ext.y;
                        block.colliderParams[2] = ext.z;
                    }
                    else if (const auto* sphere = collider->As<SphereCollider>())
                    {
                        block.colliderKind      = static_cast<uint32_t>(SceneColliderKind::Sphere);
                        block.colliderParams[0] = sphere->GetRadius();
                    }
                    else if (const auto* capsule = collider->As<CapsuleCollider>())
                    {
                        block.colliderKind      = static_cast<uint32_t>(SceneColliderKind::Capsule);
                        block.colliderParams[0] = capsule->GetRadius();
                        block.colliderParams[1] = capsule->GetCylinderHeight();
                    }
                }
                writer.WritePod(block);
            }

            if (body && body->HasOrbitState())
            {
                const OrbitState& orbit = *body->GetOrbitState();
                OrbitRecordBlock block{};
                if (const auto lockedParent = orbit.parentBody.lock())
                {
                    block.parentSerializedId = lockedParent->GetId();
                }
                else
                {
                    block.parentSerializedId = orbit.parentBodyId;
                }
                block.flags = (orbit.enabled ? OrbitFlagEnabled : 0u)
                            | (orbit.elementsDirty ? OrbitFlagElementsDirty : 0u)
                            | (orbit.stateDirty ? OrbitFlagStateDirty : 0u);
                block.semiMajorAxis            = orbit.elements.semiMajorAxis;
                block.eccentricity             = orbit.elements.eccentricity;
                block.inclination              = orbit.elements.inclination;
                block.longitudeOfAscendingNode = orbit.elements.longitudeOfAscendingNode;
                block.argumentOfPeriapsis      = orbit.elements.argumentOfPeriapsis;
                block.periapsisEpoch           = orbit.elements.periapsisEpoch;
                block.centralMu                = orbit.elements.centralMu;
                block.semiLatusRectumOverride  = orbit.elements.semiLatusRectumOverride;
                block.statePosition[0]         = orbit.state.position.x;
                block.statePosition[1]         = orbit.state.position.y;
                block.statePosition[2]         = orbit.state.position.z;
                block.stateVelocity[0]         = orbit.state.velocity.x;
                block.stateVelocity[1]         = orbit.state.velocity.y;
                block.stateVelocity[2]         = orbit.state.velocity.z;
                block.lastEvaluatedEpoch       = orbit.lastEvaluatedEpoch;
                writer.WritePod(block);
            }

            if (rigid)
            {
                RigidBodyRecordBlock block{};
                block.mass = rigid->GetMass();
                const Maths::Mat3x3D& inertia = rigid->GetLocalInertiaTensor();
                for (size_t r = 0; r < 3; ++r)
                {
                    for (size_t c = 0; c < 3; ++c)
                    {
                        block.localInertiaTensor[r * 3 + c] = inertia.m[r][c];
                    }
                }
                const Maths::Vec3D& com      = rigid->GetCenterOfMassOffset();
                const Maths::Vec3D& angVel   = rigid->GetAngularVelocity();
                const Maths::Vec3D& localLin = rigid->GetLocalLinearVelocity();
                const Maths::Vec3D& localAng = rigid->GetLocalAngularVelocity();
                block.centerOfMassOffset[0]   = com.x;
                block.centerOfMassOffset[1]   = com.y;
                block.centerOfMassOffset[2]   = com.z;
                block.angularVelocity[0]      = angVel.x;
                block.angularVelocity[1]      = angVel.y;
                block.angularVelocity[2]      = angVel.z;
                block.localLinearVelocity[0]  = localLin.x;
                block.localLinearVelocity[1]  = localLin.y;
                block.localLinearVelocity[2]  = localLin.z;
                block.localAngularVelocity[0] = localAng.x;
                block.localAngularVelocity[1] = localAng.y;
                block.localAngularVelocity[2] = localAng.z;
                block.linearDamping           = rigid->GetLinearDamping();
                block.angularDamping          = rigid->GetAngularDamping();
                block.flags = (rigid->IsKinematic() ? RbFlagKinematic : 0u)
                            | (rigid->IsRotationLocked() ? RbFlagLockRotation : 0u)
                            | (rigid->IsAutoComputeInertiaEnabled() ? RbFlagAutoComputeInertia : 0u)
                            | (rigid->UsesLocalReferenceFrame() ? RbFlagUseLocalFrame : 0u)
                            | (rigid->AppliesInertialFrameForces() ? RbFlagApplyInertialForces : 0u);
                writer.WritePod(block);
            }

            if (character)
            {
                CharacterRecordBlock block{};
                block.headPivotHeight = character->GetHeadPivotHeight();
                block.eyeDistance     = character->GetEyeDistance();
                const Maths::Vec3D& eyeOff = character->GetEyeOffset();
                block.eyeOffset[0]    = eyeOff.x;
                block.eyeOffset[1]    = eyeOff.y;
                block.eyeOffset[2]    = eyeOff.z;
                block.yaw             = character->GetYaw();
                block.pitch           = character->GetPitch();
                writer.WritePod(block);
            }

            if (celestial)
            {
                CelestialBodyRecordBlock block{};
                block.gravitationalParameter        = celestial->GetGravitationalParameter();
                block.meanRadius                    = celestial->GetMeanRadius();
                block.axialTiltRadians              = celestial->GetAxialTilt();
                block.siderealRotationPeriodSeconds = celestial->GetSiderealRotationPeriod();
                block.primeMeridianAtEpochRadians   = celestial->GetPrimeMeridianAtEpoch();
                block.rotationPhaseRadians          = celestial->GetRotationPhase();
                block.sphereOfInfluenceOverride     = celestial->GetSphereOfInfluenceOverride();
                block.flags = (celestial->IsAxialRotationEnabled() ? CbFlagAxialRotationEnabled : 0u)
                            | (celestial->HasSphereOfInfluenceOverride() ? CbFlagHasSoiOverride : 0u);
                writer.WritePod(block);
            }

            if (star)
            {
                StarRecordBlock block{};
                block.luminosityWatts            = star->GetLuminosity();
                block.effectiveTemperatureKelvin = star->GetEffectiveTemperature();
                if (const auto sun = star->GetSunLight())
                {
                    block.sunLightSerializedId = sun->GetId();
                }
                writer.WritePod(block);
            }

            if (planetoid)
            {
                PlanetoidRecordBlock block{};
                const Maths::Vec3D& radii = planetoid->GetTriaxialRadii();
                block.triaxialRadii[0]     = radii.x;
                block.triaxialRadii[1]     = radii.y;
                block.triaxialRadii[2]     = radii.z;
                block.surfaceSeed          = planetoid->GetSurfaceSeed();
                block.geometricAlbedo      = planetoid->GetGeometricAlbedo();
                block.bondAlbedo           = planetoid->GetBondAlbedo();
                const Maths::Vec3& tint    = planetoid->GetSurfaceTintColour();
                block.surfaceTintColour[0] = tint.x;
                block.surfaceTintColour[1] = tint.y;
                block.surfaceTintColour[2] = tint.z;
                if (const auto* atmo = planetoid->TryGetAtmosphere())
                {
                    block.hasAtmosphere     = 1u;
                    block.rayleighParams[0] = atmo->rayleighParams.x;
                    block.rayleighParams[1] = atmo->rayleighParams.y;
                    block.rayleighParams[2] = atmo->rayleighParams.z;
                    block.rayleighParams[3] = atmo->rayleighParams.w;
                    block.mieParams[0]      = atmo->mieParams.x;
                    block.mieParams[1]      = atmo->mieParams.y;
                    block.mieParams[2]      = atmo->mieParams.z;
                    block.mieParams[3]      = atmo->mieParams.w;
                    block.ozoneParams[0]    = atmo->ozoneParams.x;
                    block.ozoneParams[1]    = atmo->ozoneParams.y;
                    block.ozoneParams[2]    = atmo->ozoneParams.z;
                    block.ozoneParams[3]    = atmo->ozoneParams.w;
                    block.planetParams[0]   = atmo->planetParams.x;
                    block.planetParams[1]   = atmo->planetParams.y;
                    block.planetParams[2]   = atmo->planetParams.z;
                    block.planetParams[3]   = atmo->planetParams.w;
                }
                writer.WritePod(block);
            }

            if (camera)
            {
                CameraRecordBlock block{};
                block.isPerspective = camera->IsPerspective() ? 1u : 0u;
                block.fovY          = camera->GetFovY();
                block.aspectRatio   = camera->GetAspectRatio();
                block.nearZ         = camera->GetNearZ();
                block.farZ          = camera->GetFarZ();
                block.orthoWidth    = camera->GetOrthoWidth();
                block.orthoHeight   = camera->GetOrthoHeight();
                const Maths::Vec3D& target = camera->GetTarget();
                const Maths::Vec3D& up     = camera->GetUp();
                block.target[0] = target.x;
                block.target[1] = target.y;
                block.target[2] = target.z;
                block.up[0]     = up.x;
                block.up[1]     = up.y;
                block.up[2]     = up.z;
                writer.WritePod(block);
            }

            if (light)
            {
                LightRecordBlock block{};
                block.lightType        = static_cast<uint32_t>(light->GetLightType());
                block.channelMask      = light->GetChannels();
                const Maths::Vec4& col = light->GetColor();
                const Maths::Vec4& amb = light->GetAmbient();
                const Maths::Vec4& att = light->GetAttenuation();
                block.color[0] = col.x; block.color[1] = col.y; block.color[2] = col.z; block.color[3] = col.w;
                block.ambient[0] = amb.x; block.ambient[1] = amb.y; block.ambient[2] = amb.z; block.ambient[3] = amb.w;
                block.attenuation[0] = att.x; block.attenuation[1] = att.y; block.attenuation[2] = att.z; block.attenuation[3] = att.w;
                block.colourTemperature = light->GetColourTemperature();
                block.intensity         = light->GetIntensity();
                block.range             = light->GetRange();
                block.innerSpotAngle    = light->GetInnerSpotAngle();
                block.outerSpotAngle    = light->GetOuterSpotAngle();
                writer.WritePod(block);
            }
        }

        return writer.Take();
    }

    bool SceneSerialiser::DeserialiseFromBinary(Scene& outScene, std::span<const std::byte> bytes)
    {
        ByteReader reader(bytes);
        SceneBinaryHeader header{};
        if (!reader.ReadPod(header))
        {
            return false;
        }

        if (std::memcmp(header.magic, "S3SC", 4) != 0 ||
            header.version != SceneBinaryFormatVersion ||
            header.objectCount > MaxSerialisedSceneObjects)
        {
            return false;
        }

        std::string sceneName;
        if (!reader.ReadString(header.sceneNameLength, sceneName))
        {
            return false;
        }

        Scene loadedScene(std::move(sceneName));
        loadedScene.SetOrbitalEpoch(header.orbitalEpochSeconds);
        loadedScene.SetOrbitalTimeScale(header.orbitalTimeScale);

        struct DeferredLinks
        {
            std::shared_ptr<Base> object;
            uint32_t              parentSerializedId{ 0u };
            Maths::Mat4x4D        localMatrix{ Maths::Mat4x4D::Identity() };
            Maths::Mat4x4D        worldMatrix{ Maths::Mat4x4D::Identity() };
            bool                  hasOrbit{ false };
            OrbitState            orbit{};
            uint32_t              orbitParentSerializedId{ 0u };
            uint32_t              starSunLightSerializedId{ 0u };
            bool                  hasRigidLocalVel{ false };
            Maths::Vec3D          localLinearVel{};
            Maths::Vec3D          localAngularVel{};
            bool                  hasCharacter{ false };
            double                charYaw{ 0.0 };
            double                charPitch{ 0.0 };
        };

        std::vector<DeferredLinks>                     deferred;
        std::unordered_map<uint32_t, std::shared_ptr<Base>> objectBySerializedId;
        deferred.reserve(header.objectCount);
        objectBySerializedId.reserve(header.objectCount);

        for (uint32_t idx = 0; idx < header.objectCount; ++idx)
        {
            ObjectRecordPreamble preamble{};
            if (!reader.ReadPod(preamble))
            {
                return false;
            }

            std::string objName;
            if (!reader.ReadString(preamble.nameLength, objName))
            {
                return false;
            }

            std::shared_ptr<Base> created;
            switch (static_cast<SceneEntityKind>(preamble.entityKind))
            {
            case SceneEntityKind::Base:
                created = loadedScene.CreateObject<Base>(objName);
                break;
            case SceneEntityKind::Body:
                created = loadedScene.CreateBody<Body>(objName);
                break;
            case SceneEntityKind::StaticBody:
                created = loadedScene.CreateStaticBody(objName);
                break;
            case SceneEntityKind::RigidBody:
                created = loadedScene.CreateBody<RigidBody>(objName);
                break;
            case SceneEntityKind::Character:
                created = loadedScene.CreateBody<Character>(objName);
                break;
            case SceneEntityKind::CelestialBody:
                created = loadedScene.CreateBody<CelestialBody>(objName);
                break;
            case SceneEntityKind::Star:
                created = loadedScene.CreateBody<Star>(objName);
                break;
            case SceneEntityKind::Planetoid:
                created = loadedScene.CreateBody<Planetoid>(objName);
                break;
            case SceneEntityKind::Camera:
                created = loadedScene.CreateObject<Camera>(objName);
                break;
            case SceneEntityKind::Light:
                created = loadedScene.CreateLight(objName);
                break;
            default:
                return false;
            }

            created->SetActive((preamble.baseFlags & ObjFlagActive) != 0u);
            created->SetVisible((preamble.baseFlags & ObjFlagVisible) != 0u);

            DeferredLinks linkEntry{};
            linkEntry.object             = created;
            linkEntry.parentSerializedId = preamble.parentSerializedId;
            linkEntry.localMatrix        = UnpackMat4x4D(preamble.localMatrix);
            linkEntry.worldMatrix        = UnpackMat4x4D(preamble.worldMatrix);

            const uint32_t mask = preamble.componentMask;

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Body)) != 0u)
            {
                BodyRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* body = dynamic_cast<Body*>(created.get()))
                {
                    if (Assets::IsInitialised())
                    {
                        if (block.meshAssetId != 0ull)
                        {
                            body->SetMesh(Assets::LoadById<Renderer::Mesh>(AssetId(block.meshAssetId)));
                        }
                        if (block.materialAssetId != 0ull)
                        {
                            body->SetMaterial(Assets::LoadById<Renderer::Material>(AssetId(block.materialAssetId)));
                        }
                    }

                    body->SetLightChannels(block.lightChannels);
                    body->SetGrounded(block.isGrounded != 0u);
                    body->SetVelocity(Maths::Vec3D(block.velocity[0], block.velocity[1], block.velocity[2]));

                    const Maths::Vec3D colOffset(block.colliderOffset[0], block.colliderOffset[1], block.colliderOffset[2]);
                    switch (static_cast<SceneColliderKind>(block.colliderKind))
                    {
                    case SceneColliderKind::Box:
                        body->SetBoxCollider(
                            Maths::Vec3D(block.colliderParams[0], block.colliderParams[1], block.colliderParams[2]),
                            colOffset
                        );
                        break;
                    case SceneColliderKind::Sphere:
                        body->SetSphereCollider(block.colliderParams[0], colOffset);
                        break;
                    case SceneColliderKind::Capsule:
                        body->SetCapsuleCollider(block.colliderParams[0], block.colliderParams[1], colOffset);
                        break;
                    case SceneColliderKind::None:
                    default:
                        body->RemoveCollider();
                        break;
                    }
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::OrbitState)) != 0u)
            {
                OrbitRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }

                OrbitState orbit{};
                orbit.enabled                         = (block.flags & OrbitFlagEnabled) != 0u;
                orbit.elementsDirty                   = (block.flags & OrbitFlagElementsDirty) != 0u;
                orbit.stateDirty                      = (block.flags & OrbitFlagStateDirty) != 0u;
                orbit.elements.semiMajorAxis          = block.semiMajorAxis;
                orbit.elements.eccentricity           = block.eccentricity;
                orbit.elements.inclination            = block.inclination;
                orbit.elements.longitudeOfAscendingNode = block.longitudeOfAscendingNode;
                orbit.elements.argumentOfPeriapsis    = block.argumentOfPeriapsis;
                orbit.elements.periapsisEpoch         = block.periapsisEpoch;
                orbit.elements.centralMu              = block.centralMu;
                orbit.elements.semiLatusRectumOverride = block.semiLatusRectumOverride;
                orbit.state.position                  = Maths::Vec3D(block.statePosition[0], block.statePosition[1], block.statePosition[2]);
                orbit.state.velocity                  = Maths::Vec3D(block.stateVelocity[0], block.stateVelocity[1], block.stateVelocity[2]);
                orbit.lastEvaluatedEpoch              = block.lastEvaluatedEpoch;
                orbit.cachedPerifocalMatrix           = orbit.elements.GetPerifocalToInertialMatrix();

                linkEntry.hasOrbit                = true;
                linkEntry.orbit                   = orbit;
                linkEntry.orbitParentSerializedId = block.parentSerializedId;
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::RigidBody)) != 0u)
            {
                RigidBodyRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* rigid = dynamic_cast<RigidBody*>(created.get()))
                {
                    rigid->SetMass(block.mass);
                    if ((block.flags & RbFlagAutoComputeInertia) != 0u)
                    {
                        rigid->SetAutoComputeInertia(true);
                    }
                    else
                    {
                        Maths::Mat3x3D inertia{};
                        for (size_t r = 0; r < 3; ++r)
                        {
                            for (size_t c = 0; c < 3; ++c)
                            {
                                inertia.m[r][c] = block.localInertiaTensor[r * 3 + c];
                            }
                        }
                        rigid->SetLocalInertiaTensor(inertia);
                    }
                    rigid->SetCenterOfMassOffset(Maths::Vec3D(
                        block.centerOfMassOffset[0],
                        block.centerOfMassOffset[1],
                        block.centerOfMassOffset[2]
                    ));
                    rigid->SetLinearDamping(block.linearDamping);
                    rigid->SetAngularDamping(block.angularDamping);
                    rigid->SetKinematic((block.flags & RbFlagKinematic) != 0u);
                    rigid->SetLockRotation((block.flags & RbFlagLockRotation) != 0u);
                    rigid->SetUseLocalReferenceFrame((block.flags & RbFlagUseLocalFrame) != 0u);
                    rigid->SetApplyInertialFrameForces((block.flags & RbFlagApplyInertialForces) != 0u);
                    rigid->SetAngularVelocity(Maths::Vec3D(
                        block.angularVelocity[0],
                        block.angularVelocity[1],
                        block.angularVelocity[2]
                    ));

                    linkEntry.hasRigidLocalVel = true;
                    linkEntry.localLinearVel   = Maths::Vec3D(
                        block.localLinearVelocity[0],
                        block.localLinearVelocity[1],
                        block.localLinearVelocity[2]
                    );
                    linkEntry.localAngularVel  = Maths::Vec3D(
                        block.localAngularVelocity[0],
                        block.localAngularVelocity[1],
                        block.localAngularVelocity[2]
                    );
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Character)) != 0u)
            {
                CharacterRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* character = dynamic_cast<Character*>(created.get()))
                {
                    character->SetHeadPivotHeight(block.headPivotHeight);
                    character->SetEyeDistance(block.eyeDistance);
                    character->SetEyeOffset(Maths::Vec3D(block.eyeOffset[0], block.eyeOffset[1], block.eyeOffset[2]));
                    linkEntry.hasCharacter = true;
                    linkEntry.charYaw      = block.yaw;
                    linkEntry.charPitch    = block.pitch;
                }
            }

            double restoredMeanRadius = CelestialBody::DefaultMeanRadiusMetres;
            if ((mask & static_cast<uint32_t>(SceneComponentFlags::CelestialBody)) != 0u)
            {
                CelestialBodyRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                restoredMeanRadius = block.meanRadius;
                if (auto* celestial = dynamic_cast<CelestialBody*>(created.get()))
                {
                    celestial->SetGravitationalParameter(block.gravitationalParameter);
                    celestial->SetMeanRadius(block.meanRadius);
                    celestial->SetSiderealRotationPeriod(block.siderealRotationPeriodSeconds);
                    celestial->SetPrimeMeridianAtEpoch(block.primeMeridianAtEpochRadians);
                    celestial->SetAxialRotationEnabled((block.flags & CbFlagAxialRotationEnabled) != 0u);
                    if ((block.flags & CbFlagHasSoiOverride) != 0u)
                    {
                        celestial->SetSphereOfInfluenceRadius(block.sphereOfInfluenceOverride);
                    }
                    else
                    {
                        celestial->ClearSphereOfInfluenceOverride();
                    }
                    celestial->SetAxialTilt(block.axialTiltRadians);
                    celestial->SetRotationPhase(block.rotationPhaseRadians);
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Star)) != 0u)
            {
                StarRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* star = dynamic_cast<Star*>(created.get()))
                {
                    star->SetLuminosity(block.luminosityWatts);
                    star->SetEffectiveTemperature(block.effectiveTemperatureKelvin);
                    linkEntry.starSunLightSerializedId = block.sunLightSerializedId;
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Planetoid)) != 0u)
            {
                PlanetoidRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* planetoid = dynamic_cast<Planetoid*>(created.get()))
                {
                    planetoid->SetTriaxialRadii(
                        Maths::Vec3D(block.triaxialRadii[0], block.triaxialRadii[1], block.triaxialRadii[2]),
                        restoredMeanRadius
                    );
                    planetoid->SetSurfaceSeed(block.surfaceSeed);
                    planetoid->SetGeometricAlbedo(block.geometricAlbedo);
                    planetoid->SetBondAlbedo(block.bondAlbedo);
                    planetoid->SetSurfaceTintColour(Maths::Vec3(
                        block.surfaceTintColour[0],
                        block.surfaceTintColour[1],
                        block.surfaceTintColour[2]
                    ));
                    if (block.hasAtmosphere != 0u)
                    {
                        AtmosphereParameters atmo{};
                        atmo.rayleighParams = Maths::Vec4(block.rayleighParams[0], block.rayleighParams[1], block.rayleighParams[2], block.rayleighParams[3]);
                        atmo.mieParams      = Maths::Vec4(block.mieParams[0], block.mieParams[1], block.mieParams[2], block.mieParams[3]);
                        atmo.ozoneParams    = Maths::Vec4(block.ozoneParams[0], block.ozoneParams[1], block.ozoneParams[2], block.ozoneParams[3]);
                        atmo.planetParams   = Maths::Vec4(block.planetParams[0], block.planetParams[1], block.planetParams[2], block.planetParams[3]);
                        planetoid->SetAtmosphere(atmo);
                    }
                    else
                    {
                        planetoid->ClearAtmosphere();
                    }
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Camera)) != 0u)
            {
                CameraRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* camera = dynamic_cast<Camera*>(created.get()))
                {
                    if (block.isPerspective != 0u)
                    {
                        camera->SetPerspective(block.fovY, block.aspectRatio, block.nearZ, block.farZ);
                    }
                    else
                    {
                        camera->SetOrthographic(block.orthoWidth, block.orthoHeight, block.nearZ, block.farZ);
                    }
                    camera->SetLookAt(
                        linkEntry.worldMatrix.GetTranslation(),
                        Maths::Vec3D(block.target[0], block.target[1], block.target[2]),
                        Maths::Vec3D(block.up[0], block.up[1], block.up[2])
                    );
                }
            }

            if ((mask & static_cast<uint32_t>(SceneComponentFlags::Light)) != 0u)
            {
                LightRecordBlock block{};
                if (!reader.ReadPod(block))
                {
                    return false;
                }
                if (auto* light = dynamic_cast<Light*>(created.get()))
                {
                    light->SetLightType(static_cast<LightType>(block.lightType));
                    light->SetChannels(block.channelMask);
                    light->SetColourTemperature(block.colourTemperature);
                    light->SetColor(Maths::Vec4(block.color[0], block.color[1], block.color[2], block.color[3]));
                    light->SetAmbient(Maths::Vec4(block.ambient[0], block.ambient[1], block.ambient[2], block.ambient[3]));
                    light->SetAttenuation(block.attenuation[0], block.attenuation[1], block.attenuation[2]);
                    light->SetIntensity(block.intensity);
                    light->SetRange(block.range);
                    light->SetSpotAngles(block.innerSpotAngle, block.outerSpotAngle);
                }
            }

            objectBySerializedId[preamble.serializedId] = created;
            deferred.push_back(std::move(linkEntry));
        }

        // Re-establish parent-child links, transforms, orbital parents, local velocities, and Star SunLight links
        for (const auto& entry : deferred)
        {
            if (entry.parentSerializedId != 0u)
            {
                if (const auto it = objectBySerializedId.find(entry.parentSerializedId); it != objectBySerializedId.end())
                {
                    Base::SetParent(entry.object, it->second, false);
                }
            }
        }

        for (const auto& entry : deferred)
        {
            if (dynamic_cast<Camera*>(entry.object.get()) != nullptr)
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

        for (auto& entry : deferred)
        {
            if (entry.hasCharacter)
            {
                if (auto* character = dynamic_cast<Character*>(entry.object.get()))
                {
                    character->SetOrientation(entry.charYaw, entry.charPitch);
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

            if (entry.hasRigidLocalVel)
            {
                if (auto* rigid = dynamic_cast<RigidBody*>(entry.object.get()); rigid && rigid->IsOperatingInLocalFrame())
                {
                    rigid->SetLocalLinearVelocity(entry.localLinearVel);
                    rigid->SetLocalAngularVelocity(entry.localAngularVel);
                }
            }

            if (entry.hasOrbit)
            {
                if (auto* body = dynamic_cast<Body*>(entry.object.get()))
                {
                    OrbitState resolvedOrbit = entry.orbit;
                    if (entry.orbitParentSerializedId != 0u)
                    {
                        if (const auto it = objectBySerializedId.find(entry.orbitParentSerializedId); it != objectBySerializedId.end())
                        {
                            resolvedOrbit.parentBody   = it->second;
                            resolvedOrbit.parentBodyId = it->second->GetId();
                        }
                    }
                    body->SetOrbitState(resolvedOrbit);
                }
            }

            if (entry.starSunLightSerializedId != 0u)
            {
                if (auto* star = dynamic_cast<Star*>(entry.object.get()))
                {
                    if (const auto it = objectBySerializedId.find(entry.starSunLightSerializedId); it != objectBySerializedId.end())
                    {
                        star->SetSunLight(std::dynamic_pointer_cast<Light>(it->second));
                    }
                }
            }
        }

        // Restore active primary scene bindings
        if (header.cameraSerializedId != 0u)
        {
            if (const auto it = objectBySerializedId.find(header.cameraSerializedId); it != objectBySerializedId.end())
            {
                loadedScene.SetCamera(std::dynamic_pointer_cast<Camera>(it->second));
            }
        }
        if (header.characterSerializedId != 0u)
        {
            if (const auto it = objectBySerializedId.find(header.characterSerializedId); it != objectBySerializedId.end())
            {
                loadedScene.SetCharacter(std::dynamic_pointer_cast<Character>(it->second));
            }
        }
        if (header.sunLightSerializedId != 0u)
        {
            if (const auto it = objectBySerializedId.find(header.sunLightSerializedId); it != objectBySerializedId.end())
            {
                loadedScene.SetSunLight(std::dynamic_pointer_cast<Light>(it->second));
            }
        }
        if (header.starSerializedId != 0u)
        {
            if (const auto it = objectBySerializedId.find(header.starSerializedId); it != objectBySerializedId.end())
            {
                loadedScene.SetStar(std::dynamic_pointer_cast<Star>(it->second));
            }
        }

        outScene = std::move(loadedScene);
        return true;
    }

    bool SceneSerialiser::SaveToFile(const Scene& scene, const std::filesystem::path& filePath)
    {
        std::error_code ec;
        if (filePath.has_parent_path())
        {
            std::filesystem::create_directories(filePath.parent_path(), ec);
        }

        const std::vector<std::byte> payload = SerialiseToBinary(scene);
        std::ofstream stream(filePath, std::ios::binary | std::ios::trunc);
        if (!stream.is_open())
        {
            return false;
        }

        stream.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
        return stream.good();
    }

    bool SceneSerialiser::LoadFromFile(Scene& outScene, const std::filesystem::path& filePath)
    {
        MappedFile mapped;
        if (!mapped.Open(filePath))
        {
            return false;
        }
        return DeserialiseFromBinary(outScene, mapped.Bytes());
    }

    bool SceneSerialiser::LoadFromAsset(Scene& outScene, std::string_view logicalScenePath)
    {
        if (Assets::IsInitialised())
        {
            if (const auto asset = Assets::OpenBinary(logicalScenePath))
            {
                return DeserialiseFromBinary(outScene, asset->Bytes());
            }
        }

        return LoadFromFile(outScene, std::filesystem::path(logicalScenePath));
    }
}
