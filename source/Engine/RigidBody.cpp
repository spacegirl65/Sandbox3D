// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "RigidBody.h"

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr double MinPositiveMass       = 1e-9;
        constexpr double MinPositiveDimension  = 1e-6;
        constexpr double MinPositiveMoment     = 1e-12;

        [[nodiscard]] Maths::QuatD ExtractPureRotationQuat(const Maths::Mat4x4D& matrix) noexcept
        {
            const Maths::Vec3D row0(matrix.m[0][0], matrix.m[0][1], matrix.m[0][2]);
            const Maths::Vec3D row1(matrix.m[1][0], matrix.m[1][1], matrix.m[1][2]);
            const Maths::Vec3D row2(matrix.m[2][0], matrix.m[2][1], matrix.m[2][2]);

            const double sx = std::max(row0.Length(), MinPositiveDimension);
            const double sy = std::max(row1.Length(), MinPositiveDimension);
            const double sz = std::max(row2.Length(), MinPositiveDimension);

            const Maths::Vec3D unitRow0 = row0 / sx;
            const Maths::Vec3D unitRow1 = row1 / sy;
            const Maths::Vec3D unitRow2 = row2 / sz;

            const Maths::Mat3x3D pureRotation(
                unitRow0.x, unitRow0.y, unitRow0.z,
                unitRow1.x, unitRow1.y, unitRow1.z,
                unitRow2.x, unitRow2.y, unitRow2.z
            );
            return Maths::QuatD::FromRotationMatrix(pureRotation).Normalised();
        }
    }

    RigidBody::RigidBody(std::string_view name)
        : Body(name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : Body(meshHandle, name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(AssetHandle<Renderer::Mesh> meshHandle, std::shared_ptr<Collider> collider, std::string_view name)
        : Body(meshHandle, std::move(collider), name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : Body(meshHandle, materialHandle, name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(
        AssetHandle<Renderer::Mesh> meshHandle,
        std::shared_ptr<Collider> collider,
        AssetHandle<Material> materialHandle,
        std::string_view name
    )
        : Body(meshHandle, std::move(collider), materialHandle, name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : Body(std::move(mesh), name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Collider> collider, std::string_view name)
        : Body(std::move(mesh), std::move(collider), name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : Body(std::move(mesh), std::move(material), name)
    {
        RecomputeInertiaFromCollider();
    }

    RigidBody::RigidBody(
        std::shared_ptr<Renderer::Mesh> mesh,
        std::shared_ptr<Collider> collider,
        std::shared_ptr<Material> material,
        std::string_view name
    )
        : Body(std::move(mesh), std::move(collider), std::move(material), name)
    {
        RecomputeInertiaFromCollider();
    }

    void RigidBody::Update(float deltaTime)
    {
        IntegrateDynamics(static_cast<double>(deltaTime));
    }

    void RigidBody::SetPosition(const Maths::Vec3D& position)
    {
        Body::SetPosition(position);
    }

    void RigidBody::SetWorldMatrix(const Maths::Mat4x4D& worldMatrix)
    {
        Body::SetWorldMatrix(worldMatrix);
    }

    void RigidBody::SetLocalPosition(const Maths::Vec3D& localPosition)
    {
        Base::SetLocalPosition(localPosition);
    }

    void RigidBody::SetLocalMatrix(const Maths::Mat4x4D& localMatrix)
    {
        Base::SetLocalMatrix(localMatrix);
    }

    void RigidBody::OnWorldTransformUpdated() noexcept
    {
        Body::OnWorldTransformUpdated();
        ExtractLocalOrientationAndScaleFromLocalMatrix();
        ExtractOrientationFromWorldMatrix();
        if (IsOperatingInLocalFrame())
        {
            RefreshWorldVelocitiesFromLocalFrame();
        }
    }

    void RigidBody::SetCollider(std::shared_ptr<Collider> collider)
    {
        Body::SetCollider(std::move(collider));
        if (m_autoComputeInertia)
        {
            RecomputeInertiaFromCollider();
        }
    }

    void RigidBody::RemoveCollider() noexcept
    {
        Body::RemoveCollider();
        if (m_autoComputeInertia)
        {
            RecomputeInertiaFromCollider();
        }
    }

    void RigidBody::SetMass(double massKg) noexcept
    {
        if (massKg <= MinPositiveMass)
        {
            m_mass = 0.0;
            m_inverseMass = 0.0;
        }
        else
        {
            m_mass = massKg;
            m_inverseMass = 1.0 / massKg;
        }

        if (m_autoComputeInertia)
        {
            RecomputeInertiaFromCollider();
        }
    }

    void RigidBody::SetKinematic(bool kinematic) noexcept
    {
        m_isKinematic = kinematic;
        if (m_isKinematic)
        {
            ClearAccumulators();
        }
    }

    Maths::Vec3D RigidBody::GetWorldCenterOfMass() const noexcept
    {
        return GetPosition() + m_orientation.Rotate(m_centerOfMassOffset);
    }

    void RigidBody::SetLocalInertiaTensor(const Maths::Mat3x3D& inertiaTensor) noexcept
    {
        m_autoComputeInertia = false;
        m_localInertiaTensor = inertiaTensor;
        m_localInverseInertiaTensor = inertiaTensor.Inverted();
    }

    void RigidBody::SetDiagonalInertia(const Maths::Vec3D& principalMoments) noexcept
    {
        const double ix = std::max(principalMoments.x, MinPositiveMoment);
        const double iy = std::max(principalMoments.y, MinPositiveMoment);
        const double iz = std::max(principalMoments.z, MinPositiveMoment);

        m_autoComputeInertia = false;
        m_localInertiaTensor = Maths::Mat3x3D::Scale(ix, iy, iz);
        m_localInverseInertiaTensor = Maths::Mat3x3D::Scale(1.0 / ix, 1.0 / iy, 1.0 / iz);
    }

    void RigidBody::SetAutoComputeInertia(bool enabled) noexcept
    {
        m_autoComputeInertia = enabled;
        if (m_autoComputeInertia)
        {
            RecomputeInertiaFromCollider();
        }
    }

    void RigidBody::RecomputeInertiaFromCollider() noexcept
    {
        if (m_mass <= MinPositiveMass)
        {
            m_localInertiaTensor = Maths::Mat3x3D::Zero();
            m_localInverseInertiaTensor = Maths::Mat3x3D::Zero();
            return;
        }

        if (m_collider)
        {
            if (const auto* box = m_collider->As<BoxCollider>())
            {
                m_localInertiaTensor = ComputeSolidBoxInertia(m_mass, box->GetHalfExtents());
                m_localInverseInertiaTensor = m_localInertiaTensor.Inverted();
                return;
            }
            if (const auto* sphere = m_collider->As<SphereCollider>())
            {
                m_localInertiaTensor = ComputeSolidSphereInertia(m_mass, sphere->GetRadius());
                m_localInverseInertiaTensor = m_localInertiaTensor.Inverted();
                return;
            }
            if (const auto* capsule = m_collider->As<CapsuleCollider>())
            {
                m_localInertiaTensor = ComputeSolidCapsuleInertia(
                    m_mass,
                    capsule->GetRadius(),
                    capsule->GetCylinderHeight()
                );
                m_localInverseInertiaTensor = m_localInertiaTensor.Inverted();
                return;
            }
        }

        m_localInertiaTensor = ComputeSolidSphereInertia(m_mass, DefaultSphereRadius);
        m_localInverseInertiaTensor = m_localInertiaTensor.Inverted();
    }

    Maths::Mat3x3D RigidBody::GetWorldInertiaTensor() const noexcept
    {
        if (m_isKinematic || m_lockRotation || m_mass <= MinPositiveMass)
        {
            return Maths::Mat3x3D::Zero();
        }
        const Maths::Mat3x3D rot = m_orientation.ToRotationMatrix3x3();
        return rot.Transposed() * m_localInertiaTensor * rot;
    }

    Maths::Mat3x3D RigidBody::GetWorldInverseInertiaTensor() const noexcept
    {
        if (m_isKinematic || m_lockRotation || m_mass <= MinPositiveMass)
        {
            return Maths::Mat3x3D::Zero();
        }
        const Maths::Mat3x3D rot = m_orientation.ToRotationMatrix3x3();
        return rot.Transposed() * m_localInverseInertiaTensor * rot;
    }

    void RigidBody::SetOrientation(const Maths::QuatD& orientation) noexcept
    {
        m_orientation = orientation.Normalised();
        SynchroniseWorldMatrixFromOrientation(GetPosition());
    }

    void RigidBody::SetVelocity(const Maths::Vec3D& velocity) noexcept
    {
        m_worldVelocity = velocity;
        if (IsOperatingInLocalFrame())
        {
            RefreshLocalVelocitiesFromWorldFrame();
        }
        else
        {
            m_localLinearVelocity = velocity;
        }
    }

    void RigidBody::SetAngularVelocity(const Maths::Vec3D& angularVelocity) noexcept
    {
        m_angularVelocity = angularVelocity;
        if (IsOperatingInLocalFrame())
        {
            RefreshLocalVelocitiesFromWorldFrame();
        }
        else
        {
            m_localAngularVelocity = angularVelocity;
        }
    }

    Maths::Vec3D RigidBody::GetPointVelocity(const Maths::Vec3D& worldPoint) const noexcept
    {
        const Maths::Vec3D leverArm = worldPoint - GetWorldCenterOfMass();
        return m_worldVelocity + m_angularVelocity.Cross(leverArm);
    }

    Maths::Vec3D RigidBody::GetAngularMomentum() const noexcept
    {
        return GetWorldInertiaTensor().TransformVector(m_angularVelocity);
    }

    void RigidBody::SetLinearDamping(double damping) noexcept
    {
        m_linearDamping = std::max(0.0, damping);
    }

    void RigidBody::SetAngularDamping(double damping) noexcept
    {
        m_angularDamping = std::max(0.0, damping);
    }

    void RigidBody::SetUseLocalReferenceFrame(bool enabled) noexcept
    {
        if (m_useLocalReferenceFrame == enabled)
        {
            return;
        }

        m_useLocalReferenceFrame = enabled;
        if (IsOperatingInLocalFrame())
        {
            RefreshLocalVelocitiesFromWorldFrame();
        }
    }

    void RigidBody::SetLocalOrientation(const Maths::QuatD& localOrientation) noexcept
    {
        m_localOrientation = localOrientation.Normalised();
        SynchroniseLocalMatrixFromOrientation(GetLocalPosition());
        RecomputeWorldFromParent();
    }

    void RigidBody::SetLocalLinearVelocity(const Maths::Vec3D& localVelocity) noexcept
    {
        m_localLinearVelocity = localVelocity;
        if (IsOperatingInLocalFrame())
        {
            RefreshWorldVelocitiesFromLocalFrame();
        }
        else
        {
            m_worldVelocity = localVelocity;
        }
    }

    void RigidBody::SetLocalAngularVelocity(const Maths::Vec3D& localAngularVelocity) noexcept
    {
        m_localAngularVelocity = localAngularVelocity;
        if (IsOperatingInLocalFrame())
        {
            RefreshWorldVelocitiesFromLocalFrame();
        }
        else
        {
            m_angularVelocity = localAngularVelocity;
        }
    }

    void RigidBody::AddForce(const Maths::Vec3D& worldForce) noexcept
    {
        if (!m_isKinematic)
        {
            m_accumulatedForce += worldForce;
        }
    }

    void RigidBody::AddRelativeForce(const Maths::Vec3D& localForce) noexcept
    {
        if (!m_isKinematic)
        {
            m_accumulatedForce += m_orientation.Rotate(localForce);
        }
    }

    void RigidBody::AddForceAtWorldPoint(const Maths::Vec3D& worldForce, const Maths::Vec3D& worldPoint) noexcept
    {
        if (m_isKinematic)
        {
            return;
        }

        m_accumulatedForce += worldForce;
        if (!m_lockRotation)
        {
            const Maths::Vec3D leverArm = worldPoint - GetWorldCenterOfMass();
            m_accumulatedTorque += leverArm.Cross(worldForce);
        }
    }

    void RigidBody::AddForceAtLocalPoint(const Maths::Vec3D& localForce, const Maths::Vec3D& localPoint) noexcept
    {
        if (m_isKinematic)
        {
            return;
        }

        const Maths::Vec3D worldForce = m_orientation.Rotate(localForce);
        const Maths::Vec3D worldOffsetFromOrigin = m_orientation.Rotate(localPoint);
        AddForceAtWorldPoint(worldForce, GetPosition() + worldOffsetFromOrigin);
    }

    void RigidBody::AddTorque(const Maths::Vec3D& worldTorque) noexcept
    {
        if (!m_isKinematic && !m_lockRotation)
        {
            m_accumulatedTorque += worldTorque;
        }
    }

    void RigidBody::AddRelativeTorque(const Maths::Vec3D& localTorque) noexcept
    {
        if (!m_isKinematic && !m_lockRotation)
        {
            m_accumulatedTorque += m_orientation.Rotate(localTorque);
        }
    }

    void RigidBody::ApplyLinearImpulse(const Maths::Vec3D& worldImpulse) noexcept
    {
        const double invMass = GetInverseMass();
        if (invMass > 0.0)
        {
            SetVelocity(m_worldVelocity + worldImpulse * invMass);
        }
    }

    void RigidBody::ApplyAngularImpulse(const Maths::Vec3D& worldAngularImpulse) noexcept
    {
        if (!m_isKinematic && !m_lockRotation)
        {
            SetAngularVelocity(m_angularVelocity + GetWorldInverseInertiaTensor().TransformVector(worldAngularImpulse));
        }
    }

    void RigidBody::ApplyImpulseAtWorldPoint(const Maths::Vec3D& worldImpulse, const Maths::Vec3D& worldPoint) noexcept
    {
        ApplyLinearImpulse(worldImpulse);
        if (!m_isKinematic && !m_lockRotation)
        {
            const Maths::Vec3D leverArm = worldPoint - GetWorldCenterOfMass();
            ApplyAngularImpulse(leverArm.Cross(worldImpulse));
        }
    }

    void RigidBody::ClearAccumulators() noexcept
    {
        m_accumulatedForce  = Maths::Vec3D::Zero();
        m_accumulatedTorque = Maths::Vec3D::Zero();
    }

    void RigidBody::IntegrateDynamics(double deltaTime) noexcept
    {
        if (deltaTime <= 0.0)
        {
            ClearAccumulators();
            return;
        }

        const bool hasActiveOrbit = m_orbitState.has_value() && m_orbitState->enabled;

        if (const Base* parent = GetParentRaw(); parent != nullptr && m_useLocalReferenceFrame)
        {
            const Maths::QuatD parentOrient    = ExtractPureRotationQuat(parent->GetWorldMatrix());
            const Maths::QuatD parentInvOrient = parentOrient.Conjugate();

            if (m_isKinematic || hasActiveOrbit)
            {
                const Maths::Vec3D newLocalPos = hasActiveOrbit
                    ? GetLocalPosition()
                    : (GetLocalPosition() + m_localLinearVelocity * deltaTime);
                if (!m_lockRotation && !m_localAngularVelocity.IsZero())
                {
                    m_localOrientation = m_localOrientation.Integrate(m_localAngularVelocity, deltaTime);
                }
                SynchroniseLocalMatrixFromOrientation(newLocalPos);
                ClearAccumulators();
                RecomputeWorldFromParent();
                return;
            }

            const double invMass           = GetInverseMass();
            Maths::Vec3D localForce        = parentInvOrient.Rotate(m_accumulatedForce);
            const Maths::Vec3D localTorque = parentInvOrient.Rotate(m_accumulatedTorque);

            // Optional rotating-frame centrifugal and Coriolis fictitious forces relative to a spinning parent frame
            if (m_applyInertialFrameForces && invMass > 0.0)
            {
                const Maths::Vec3D parentWorldOmega = parent->GetFrameAngularVelocity();
                if (!parentWorldOmega.IsZero())
                {
                    constexpr double coriolisFactor     = 2.0;
                    const Maths::Vec3D parentOmegaLocal = parentInvOrient.Rotate(parentWorldOmega);
                    const Maths::Vec3D localPos         = GetLocalPosition();
                    const Maths::Vec3D centrifugalAccel = -parentOmegaLocal.Cross(parentOmegaLocal.Cross(localPos));
                    const Maths::Vec3D coriolisAccel    = -coriolisFactor * parentOmegaLocal.Cross(m_localLinearVelocity);
                    localForce += (centrifugalAccel + coriolisAccel) * m_mass;
                }
            }

            if (invMass > 0.0)
            {
                m_localLinearVelocity += (localForce * invMass) * deltaTime;
            }

            if (m_linearDamping > 0.0)
            {
                m_localLinearVelocity *= std::exp(-m_linearDamping * deltaTime);
            }

            const Maths::Vec3D newLocalPos = GetLocalPosition() + m_localLinearVelocity * deltaTime;

            if (!m_lockRotation && invMass > 0.0)
            {
                const Maths::Mat3x3D localRot              = m_localOrientation.ToRotationMatrix3x3();
                const Maths::Mat3x3D parentFrameInertia    = localRot.Transposed() * m_localInertiaTensor * localRot;
                const Maths::Mat3x3D parentFrameInvInertia = localRot.Transposed() * m_localInverseInertiaTensor * localRot;
                const Maths::Vec3D angularMomentum         = parentFrameInertia.TransformVector(m_localAngularVelocity);
                const Maths::Vec3D gyroscopicTorque        = m_localAngularVelocity.Cross(angularMomentum);
                const Maths::Vec3D angularAccel            = parentFrameInvInertia.TransformVector(localTorque - gyroscopicTorque);

                m_localAngularVelocity += angularAccel * deltaTime;
                if (m_angularDamping > 0.0)
                {
                    m_localAngularVelocity *= std::exp(-m_angularDamping * deltaTime);
                }

                if (!m_localAngularVelocity.IsZero())
                {
                    m_localOrientation = m_localOrientation.Integrate(m_localAngularVelocity, deltaTime);
                }
            }

            SynchroniseLocalMatrixFromOrientation(newLocalPos);
            ClearAccumulators();
            RecomputeWorldFromParent();
            return;
        }

        if (m_isKinematic || hasActiveOrbit)
        {
            // Kinematic and Keplerian-guided bodies bypass translational force integration while preserving attitude spin
            const Maths::Vec3D pos = hasActiveOrbit
                ? GetPosition()
                : (GetPosition() + m_worldVelocity * deltaTime);
            if (!m_lockRotation && !m_angularVelocity.IsZero())
            {
                m_orientation = m_orientation.Integrate(m_angularVelocity, deltaTime);
            }
            ClearAccumulators();
            SynchroniseWorldMatrixFromOrientation(pos);
            return;
        }

        // Symplectic Euler translational step
        const double invMass = GetInverseMass();
        if (invMass > 0.0)
        {
            const Maths::Vec3D linearAcceleration = m_accumulatedForce * invMass;
            m_worldVelocity += linearAcceleration * deltaTime;
        }

        if (m_linearDamping > 0.0)
        {
            m_worldVelocity *= std::exp(-m_linearDamping * deltaTime);
        }

        const Maths::Vec3D newPosition = GetPosition() + m_worldVelocity * deltaTime;

        // Euler rotational step including triaxial gyroscopic precession omega x (I * omega)
        if (!m_lockRotation && invMass > 0.0)
        {
            const Maths::Mat3x3D worldInertia    = GetWorldInertiaTensor();
            const Maths::Mat3x3D worldInvInertia = GetWorldInverseInertiaTensor();
            const Maths::Vec3D angularMomentum   = worldInertia.TransformVector(m_angularVelocity);
            const Maths::Vec3D gyroscopicTorque  = m_angularVelocity.Cross(angularMomentum);
            const Maths::Vec3D netTorque         = m_accumulatedTorque - gyroscopicTorque;
            const Maths::Vec3D angularAccel      = worldInvInertia.TransformVector(netTorque);

            m_angularVelocity += angularAccel * deltaTime;
            if (m_angularDamping > 0.0)
            {
                m_angularVelocity *= std::exp(-m_angularDamping * deltaTime);
            }

            if (!m_angularVelocity.IsZero())
            {
                m_orientation = m_orientation.Integrate(m_angularVelocity, deltaTime);
            }
        }

        m_localLinearVelocity  = m_worldVelocity;
        m_localAngularVelocity = m_angularVelocity;
        ClearAccumulators();
        SynchroniseWorldMatrixFromOrientation(newPosition);
    }

    void RigidBody::UpdateRenderLod(
        [[maybe_unused]] const Maths::Vec3D& cameraWorldPosition,
        [[maybe_unused]] double viewportVerticalFovRadians
    ) noexcept
    {
    }

    bool RigidBody::IsRenderable() const noexcept
    {
        return UsesCustomRenderItems() || Body::IsRenderable();
    }

    std::span<const Renderer::RenderItem> RigidBody::GetRenderItems() const noexcept
    {
        if (!m_isVisible)
        {
            return {};
        }

        if (UsesCustomRenderItems())
        {
            m_customRenderItems.clear();
            BuildCustomRenderItems(m_customRenderItems);
            for (auto& item : m_customRenderItems)
            {
                if (item.owner == nullptr)
                {
                    item.owner = this;
                }
            }
            return m_customRenderItems;
        }

        return Body::GetRenderItems();
    }

    void RigidBody::BuildCustomRenderItems([[maybe_unused]] std::vector<Renderer::RenderItem>& outItems) const
    {
    }

    Maths::Mat3x3D RigidBody::ComputeSolidBoxInertia(double massKg, const Maths::Vec3D& halfExtents) noexcept
    {
        constexpr double oneThird = 1.0 / 3.0;
        const double m  = std::max(massKg, MinPositiveMass);
        const double hx = std::max(std::abs(halfExtents.x), MinPositiveDimension);
        const double hy = std::max(std::abs(halfExtents.y), MinPositiveDimension);
        const double hz = std::max(std::abs(halfExtents.z), MinPositiveDimension);

        const double ix = std::max(oneThird * m * (hy * hy + hz * hz), MinPositiveMoment);
        const double iy = std::max(oneThird * m * (hz * hz + hx * hx), MinPositiveMoment);
        const double iz = std::max(oneThird * m * (hx * hx + hy * hy), MinPositiveMoment);
        return Maths::Mat3x3D::Scale(ix, iy, iz);
    }

    Maths::Mat3x3D RigidBody::ComputeSolidSphereInertia(double massKg, double radius) noexcept
    {
        constexpr double twoFifths = 0.4;
        const double m = std::max(massKg, MinPositiveMass);
        const double r = std::max(std::abs(radius), MinPositiveDimension);
        const double moment = std::max(twoFifths * m * r * r, MinPositiveMoment);
        return Maths::Mat3x3D::Scale(moment, moment, moment);
    }

    Maths::Mat3x3D RigidBody::ComputeSolidCapsuleInertia(double massKg, double radius, double cylinderHeight) noexcept
    {
        constexpr double fourThirds  = 4.0 / 3.0;
        constexpr double half        = 0.5;
        constexpr double twoFifths   = 0.4;
        constexpr double oneTwelfth  = 1.0 / 12.0;
        constexpr double oneQuarter  = 0.25;
        constexpr double threeEighths = 0.375;

        const double m = std::max(massKg, MinPositiveMass);
        const double r = std::max(std::abs(radius), MinPositiveDimension);
        const double h = std::max(0.0, cylinderHeight);

        const double rSq = r * r;
        const double hSq = h * h;
        const double cylVolume    = Maths::Pi<double> * rSq * h;
        const double sphereVolume = fourThirds * Maths::Pi<double> * rSq * r;
        const double totalVolume  = std::max(cylVolume + sphereVolume, MinPositiveMoment);

        const double cylMass    = m * (cylVolume / totalVolume);
        const double sphereMass = m * (sphereVolume / totalVolume);

        const double iAxial = std::max(half * cylMass * rSq + twoFifths * sphereMass * rSq, MinPositiveMoment);
        const double iTransverse = std::max(
            cylMass * (oneTwelfth * hSq + oneQuarter * rSq)
            + sphereMass * (twoFifths * rSq + oneQuarter * hSq + threeEighths * h * r),
            MinPositiveMoment
        );

        return Maths::Mat3x3D::Scale(iTransverse, iAxial, iTransverse);
    }

    void RigidBody::SynchroniseWorldMatrixFromOrientation(const Maths::Vec3D& position) noexcept
    {
        Maths::Mat4x4D newWorld = Maths::Mat4x4D::Scale(m_localScale) * m_orientation.ToRotationMatrix4x4();
        newWorld.SetTranslation(position);
        Body::SetWorldMatrix(newWorld);
    }

    void RigidBody::SynchroniseLocalMatrixFromOrientation(const Maths::Vec3D& localPosition) noexcept
    {
        m_localMatrix = Maths::Mat4x4D::Scale(m_localScale) * m_localOrientation.ToRotationMatrix4x4();
        m_localMatrix.SetTranslation(localPosition);
    }

    void RigidBody::ExtractOrientationFromWorldMatrix() noexcept
    {
        m_orientation = ExtractPureRotationQuat(m_worldMatrix);
    }

    void RigidBody::ExtractLocalOrientationAndScaleFromLocalMatrix() noexcept
    {
        const Maths::Vec3D row0(m_localMatrix.m[0][0], m_localMatrix.m[0][1], m_localMatrix.m[0][2]);
        const Maths::Vec3D row1(m_localMatrix.m[1][0], m_localMatrix.m[1][1], m_localMatrix.m[1][2]);
        const Maths::Vec3D row2(m_localMatrix.m[2][0], m_localMatrix.m[2][1], m_localMatrix.m[2][2]);

        const double sx = std::max(row0.Length(), MinPositiveDimension);
        const double sy = std::max(row1.Length(), MinPositiveDimension);
        const double sz = std::max(row2.Length(), MinPositiveDimension);
        m_localScale = Maths::Vec3D(sx, sy, sz);

        const Maths::Vec3D unitRow0 = row0 / sx;
        const Maths::Vec3D unitRow1 = row1 / sy;
        const Maths::Vec3D unitRow2 = row2 / sz;

        const Maths::Mat3x3D pureRotation(
            unitRow0.x, unitRow0.y, unitRow0.z,
            unitRow1.x, unitRow1.y, unitRow1.z,
            unitRow2.x, unitRow2.y, unitRow2.z
        );
        m_localOrientation = Maths::QuatD::FromRotationMatrix(pureRotation).Normalised();
    }

    void RigidBody::RefreshWorldVelocitiesFromLocalFrame() noexcept
    {
        const Base* parent = GetParentRaw();
        if (!parent)
        {
            m_worldVelocity   = m_localLinearVelocity;
            m_angularVelocity = m_localAngularVelocity;
            return;
        }

        const Maths::Mat4x4D& parentWorld     = parent->GetWorldMatrix();
        const Maths::QuatD    parentOrient    = ExtractPureRotationQuat(parentWorld);
        const Maths::Vec3D    parentLinearVel = parent->GetFrameLinearVelocity();
        const Maths::Vec3D    parentAngVel    = parent->GetFrameAngularVelocity();
        const Maths::Vec3D    worldOffset     = parentWorld.TransformDirection(GetLocalPosition());

        m_worldVelocity   = parentLinearVel + parentOrient.Rotate(m_localLinearVelocity) + parentAngVel.Cross(worldOffset);
        m_angularVelocity = parentAngVel + parentOrient.Rotate(m_localAngularVelocity);
    }

    void RigidBody::RefreshLocalVelocitiesFromWorldFrame() noexcept
    {
        const Base* parent = GetParentRaw();
        if (!parent)
        {
            m_localLinearVelocity  = m_worldVelocity;
            m_localAngularVelocity = m_angularVelocity;
            return;
        }

        const Maths::Mat4x4D& parentWorld     = parent->GetWorldMatrix();
        const Maths::QuatD    parentInvOrient = ExtractPureRotationQuat(parentWorld).Conjugate();
        const Maths::Vec3D    parentLinearVel = parent->GetFrameLinearVelocity();
        const Maths::Vec3D    parentAngVel    = parent->GetFrameAngularVelocity();
        const Maths::Vec3D    worldOffset     = parentWorld.TransformDirection(GetLocalPosition());

        m_localLinearVelocity  = parentInvOrient.Rotate(m_worldVelocity - parentLinearVel - parentAngVel.Cross(worldOffset));
        m_localAngularVelocity = parentInvOrient.Rotate(m_angularVelocity - parentAngVel);
    }
}
