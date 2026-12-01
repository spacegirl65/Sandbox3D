// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Body.h"

#include <vector>

namespace Sandbox3D::Engine
{
    // Six-degree-of-freedom Newtonian rigid body supporting double-precision translational and Euler rotational dynamics
    // Provides extensible virtual render and distance-LOD hooks for game-layer subclasses such as Spacecraft
    class RigidBody : public Body
    {
    public:
        static constexpr double DefaultMassKg       = 1.0;
        static constexpr double DefaultSphereRadius = 0.5;

        explicit RigidBody(std::string_view name = "RigidBody");
        explicit RigidBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name = "RigidBody");
        RigidBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name = "RigidBody");
        RigidBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name = "RigidBody");
        RigidBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, AssetHandle<Material> materialHandle, std::string_view name = "RigidBody");
        explicit RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name = "RigidBody");
        RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name = "RigidBody");
        RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name = "RigidBody");
        RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::shared_ptr<Material> material, std::string_view name = "RigidBody");
        ~RigidBody() override = default;

        RigidBody(const RigidBody&) = delete;
        RigidBody& operator=(const RigidBody&) = delete;
        RigidBody(RigidBody&&) noexcept = default;
        RigidBody& operator=(RigidBody&&) noexcept = default;

        // Polymorphic simulation lifecycle overrides
        void Update(float deltaTime) override;
        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "RigidBody"; }

        // Spatial transform and collider overrides keeping orientation, scale, and inertia synchronised
        void SetPosition(const Maths::Vec3D& position) override;
        void SetWorldMatrix(const Maths::Mat4x4D& worldMatrix) override;
        void SetLocalPosition(const Maths::Vec3D& localPosition) override;
        void SetLocalMatrix(const Maths::Mat4x4D& localMatrix) override;
        void SetCollider(std::shared_ptr<Collider> collider) override;
        void RemoveCollider() noexcept override;

        // Mass, kinematic mode, and centre-of-mass properties (SI units: kg, m)
        void SetMass(double massKg) noexcept;
        [[nodiscard]] double GetMass() const noexcept { return m_mass; }
        [[nodiscard]] double GetInverseMass() const noexcept { return m_isKinematic ? 0.0 : m_inverseMass; }

        void SetKinematic(bool kinematic) noexcept;
        [[nodiscard]] bool IsKinematic() const noexcept { return m_isKinematic; }

        void SetLockRotation(bool lockRotation) noexcept { m_lockRotation = lockRotation; }
        [[nodiscard]] bool IsRotationLocked() const noexcept { return m_lockRotation; }

        void SetCenterOfMassOffset(const Maths::Vec3D& localOffset) noexcept { m_centerOfMassOffset = localOffset; }
        [[nodiscard]] const Maths::Vec3D& GetCenterOfMassOffset() const noexcept { return m_centerOfMassOffset; }
        [[nodiscard]] Maths::Vec3D GetWorldCenterOfMass() const noexcept;

        // Local and world-space inertia tensors (SI units: kg * m^2)
        void SetLocalInertiaTensor(const Maths::Mat3x3D& inertiaTensor) noexcept;
        void SetDiagonalInertia(const Maths::Vec3D& principalMoments) noexcept;
        void SetAutoComputeInertia(bool enabled) noexcept;
        [[nodiscard]] bool IsAutoComputeInertiaEnabled() const noexcept { return m_autoComputeInertia; }
        void RecomputeInertiaFromCollider() noexcept;

        [[nodiscard]] const Maths::Mat3x3D& GetLocalInertiaTensor() const noexcept { return m_localInertiaTensor; }
        [[nodiscard]] const Maths::Mat3x3D& GetLocalInverseInertiaTensor() const noexcept { return m_localInverseInertiaTensor; }
        [[nodiscard]] Maths::Mat3x3D GetWorldInertiaTensor() const noexcept;
        [[nodiscard]] Maths::Mat3x3D GetWorldInverseInertiaTensor() const noexcept;

        // Orientation, linear velocity, angular velocity, and vacuum/drag damping (SI units: m/s, rad/s)
        void SetOrientation(const Maths::QuatD& orientation) noexcept;
        [[nodiscard]] const Maths::QuatD& GetOrientation() const noexcept { return m_orientation; }

        void SetVelocity(const Maths::Vec3D& velocity) noexcept override;
        void SetLinearVelocity(const Maths::Vec3D& velocity) noexcept { SetVelocity(velocity); }
        [[nodiscard]] const Maths::Vec3D& GetLinearVelocity() const noexcept { return GetVelocity(); }

        void SetAngularVelocity(const Maths::Vec3D& angularVelocity) noexcept;
        [[nodiscard]] const Maths::Vec3D& GetAngularVelocity() const noexcept { return m_angularVelocity; }
        [[nodiscard]] Maths::Vec3D GetFrameAngularVelocity() const noexcept override { return m_angularVelocity; }

        [[nodiscard]] Maths::Vec3D GetPointVelocity(const Maths::Vec3D& worldPoint) const noexcept;
        [[nodiscard]] Maths::Vec3D GetAngularMomentum() const noexcept;

        void SetLinearDamping(double damping) noexcept;
        [[nodiscard]] double GetLinearDamping() const noexcept { return m_linearDamping; }

        void SetAngularDamping(double damping) noexcept;
        [[nodiscard]] double GetAngularDamping() const noexcept { return m_angularDamping; }

        // Modular parent-relative local reference frame configuration and state
        void SetUseLocalReferenceFrame(bool enabled) noexcept;
        [[nodiscard]] bool UsesLocalReferenceFrame() const noexcept { return m_useLocalReferenceFrame; }
        [[nodiscard]] bool IsOperatingInLocalFrame() const noexcept { return m_useLocalReferenceFrame && HasParent(); }

        void SetApplyInertialFrameForces(bool enabled) noexcept { m_applyInertialFrameForces = enabled; }
        [[nodiscard]] bool AppliesInertialFrameForces() const noexcept { return m_applyInertialFrameForces; }

        void SetLocalOrientation(const Maths::QuatD& localOrientation) noexcept;
        [[nodiscard]] const Maths::QuatD& GetLocalOrientation() const noexcept { return m_localOrientation; }

        void SetLocalLinearVelocity(const Maths::Vec3D& localVelocity) noexcept;
        [[nodiscard]] const Maths::Vec3D& GetLocalLinearVelocity() const noexcept { return m_localLinearVelocity; }

        void SetLocalAngularVelocity(const Maths::Vec3D& localAngularVelocity) noexcept;
        [[nodiscard]] const Maths::Vec3D& GetLocalAngularVelocity() const noexcept { return m_localAngularVelocity; }

        // Force, torque, and instantaneous impulse accumulation (SI units: N, N * m, N * s)
        void AddForce(const Maths::Vec3D& worldForce) noexcept;
        void AddRelativeForce(const Maths::Vec3D& localForce) noexcept;
        void AddForceAtWorldPoint(const Maths::Vec3D& worldForce, const Maths::Vec3D& worldPoint) noexcept;
        void AddForceAtLocalPoint(const Maths::Vec3D& localForce, const Maths::Vec3D& localPoint) noexcept;

        void AddTorque(const Maths::Vec3D& worldTorque) noexcept;
        void AddRelativeTorque(const Maths::Vec3D& localTorque) noexcept;

        void ApplyLinearImpulse(const Maths::Vec3D& worldImpulse) noexcept;
        void ApplyAngularImpulse(const Maths::Vec3D& worldAngularImpulse) noexcept;
        void ApplyImpulseAtWorldPoint(const Maths::Vec3D& worldImpulse, const Maths::Vec3D& worldPoint) noexcept;

        [[nodiscard]] const Maths::Vec3D& GetAccumulatedForce() const noexcept { return m_accumulatedForce; }
        [[nodiscard]] const Maths::Vec3D& GetAccumulatedTorque() const noexcept { return m_accumulatedTorque; }
        void ClearAccumulators() noexcept;

        // Integrates translational and Euler rotational equations of motion over deltaTime (s) and clears accumulators
        virtual void IntegrateDynamics(double deltaTime) noexcept;

        // Extensible rendering and distance-LOD hooks for game-layer subclasses (e.g. multi-part Spacecraft or custom impostors)
        virtual void UpdateRenderLod(const Maths::Vec3D& cameraWorldPosition, double viewportVerticalFovRadians) noexcept;
        [[nodiscard]] bool IsRenderable() const noexcept override;
        [[nodiscard]] std::span<const Renderer::RenderItem> GetRenderItems() const noexcept override;

        // Analytical inertia tensor builders for standard uniform-density primitives
        [[nodiscard]] static Maths::Mat3x3D ComputeSolidBoxInertia(double massKg, const Maths::Vec3D& halfExtents) noexcept;
        [[nodiscard]] static Maths::Mat3x3D ComputeSolidSphereInertia(double massKg, double radius) noexcept;
        [[nodiscard]] static Maths::Mat3x3D ComputeSolidCapsuleInertia(double massKg, double radius, double cylinderHeight) noexcept;

    protected:
        void OnWorldTransformUpdated() noexcept override;

        // Subclasses returning true from UsesCustomRenderItems populate multi-part or custom-LOD RenderItems in BuildCustomRenderItems
        [[nodiscard]] virtual bool UsesCustomRenderItems() const noexcept { return false; }
        virtual void BuildCustomRenderItems(std::vector<Renderer::RenderItem>& outItems) const;

        void SynchroniseWorldMatrixFromOrientation(const Maths::Vec3D& position) noexcept;
        void SynchroniseLocalMatrixFromOrientation(const Maths::Vec3D& localPosition) noexcept;
        void ExtractOrientationFromWorldMatrix() noexcept;
        void ExtractLocalOrientationAndScaleFromLocalMatrix() noexcept;
        void RefreshWorldVelocitiesFromLocalFrame() noexcept;
        void RefreshLocalVelocitiesFromWorldFrame() noexcept;

    protected:
        double                                    m_mass{ DefaultMassKg };
        double                                    m_inverseMass{ 1.0 / DefaultMassKg };
        Maths::Mat3x3D                            m_localInertiaTensor{ Maths::Mat3x3D::Identity() };
        Maths::Mat3x3D                            m_localInverseInertiaTensor{ Maths::Mat3x3D::Identity() };
        Maths::Vec3D                              m_centerOfMassOffset{ 0.0, 0.0, 0.0 };
        Maths::QuatD                              m_orientation{ Maths::QuatD::Identity() };
        Maths::QuatD                              m_localOrientation{ Maths::QuatD::Identity() };
        Maths::Vec3D                              m_localScale{ 1.0, 1.0, 1.0 };
        Maths::Vec3D                              m_angularVelocity{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                              m_localLinearVelocity{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                              m_localAngularVelocity{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                              m_accumulatedForce{ 0.0, 0.0, 0.0 };
        Maths::Vec3D                              m_accumulatedTorque{ 0.0, 0.0, 0.0 };
        double                                    m_linearDamping{ 0.0 };
        double                                    m_angularDamping{ 0.0 };
        bool                                      m_isKinematic{ false };
        bool                                      m_lockRotation{ false };
        bool                                      m_autoComputeInertia{ true };
        bool                                      m_useLocalReferenceFrame{ true };
        bool                                      m_applyInertialFrameForces{ false };
        mutable std::vector<Renderer::RenderItem> m_customRenderItems;
    };
}
