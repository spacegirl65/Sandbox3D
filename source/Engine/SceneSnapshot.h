// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Base.h"
#include "Body.h"
#include "Camera.h"
#include "CelestialBody.h"
#include "Character.h"
#include "Light.h"
#include "Planetoid.h"
#include "RigidBody.h"
#include "Star.h"
#include "Renderer/RenderItem.h"

#include <cstdint>
#include <memory>
#include <string>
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
        std::optional<OrbitState>        orbitState{};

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

        bool                             hasCelestialBody{ false };
        double                           gravitationalParameter{ 0.0 };
        double                           meanRadius{ CelestialBody::DefaultMeanRadiusMetres };
        double                           axialTiltRadians{ 0.0 };
        double                           siderealRotationPeriodSeconds{ 0.0 };
        double                           primeMeridianAtEpochRadians{ 0.0 };
        double                           rotationPhaseRadians{ 0.0 };
        double                           sphereOfInfluenceOverride{ 0.0 };
        bool                             axialRotationEnabled{ true };
        bool                             hasSphereOfInfluenceOverride{ false };

        bool                             hasStar{ false };
        double                           luminosityWatts{ Maths::PhysicalConstants::SolarLuminosity };
        double                           effectiveTemperatureKelvin{ Maths::PhysicalConstants::SolarEffectiveTemperature };
        std::weak_ptr<Light>             starSunLight{};

        bool                                hasPlanetoid{ false };
        Maths::Vec3D                        triaxialRadii{ CelestialBody::DefaultMeanRadiusMetres, CelestialBody::DefaultMeanRadiusMetres, CelestialBody::DefaultMeanRadiusMetres };
        uint64_t                            surfaceSeed{ Planetoid::DefaultSurfaceSeed };
        double                              geometricAlbedo{ Planetoid::DefaultGeometricAlbedo };
        double                              bondAlbedo{ Planetoid::DefaultBondAlbedo };
        Maths::Vec3                         surfaceTintColour{ 0.5f, 0.5f, 0.5f };
        std::optional<AtmosphereParameters> atmosphere{};
        std::shared_ptr<PlanetoidSurface>   planetoidSurface{};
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
        std::shared_ptr<Star>               star;
        double                              orbitalEpochSeconds{ 0.0 };
        double                              orbitalTimeScale{ 1.0 };
        std::vector<Renderer::RenderItem>   renderItems;
    };
}
