// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Character.h"
#include "Maths/Quat.h"

#include <windows.h>

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Engine
{
    using Maths::Vec3D;
    using Maths::Mat4x4D;
    using Maths::QuatD;

    Character::Character(std::string_view name)
        : RigidBody(name)
        , m_camera(std::make_unique<Camera>(std::string(name) + "EyeCamera"))
    {
        constexpr double colliderRadius    = 0.35;
        constexpr double colliderCylHeight = 1.07;
        const Vec3D colliderOffset(0.0, 0.885, 0.0);
        SetMass(DefaultCharacterMassKg);
        SetLockRotation(true);
        SetCapsuleCollider(colliderRadius, colliderCylHeight, colliderOffset);

        SynchroniseTransforms();
    }

    Character::Character(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : RigidBody(meshHandle, name)
        , m_camera(std::make_unique<Camera>(std::string(name) + "EyeCamera"))
    {
        constexpr double colliderRadius    = 0.35;
        constexpr double colliderCylHeight = 1.07;
        const Vec3D colliderOffset(0.0, 0.885, 0.0);
        SetMass(DefaultCharacterMassKg);
        SetLockRotation(true);
        SetCapsuleCollider(colliderRadius, colliderCylHeight, colliderOffset);

        SynchroniseTransforms();
    }

    Character::Character(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : RigidBody(std::move(mesh), name)
        , m_camera(std::make_unique<Camera>(std::string(name) + "EyeCamera"))
    {
        constexpr double colliderRadius    = 0.35;
        constexpr double colliderCylHeight = 1.07;
        const Vec3D colliderOffset(0.0, 0.885, 0.0);
        SetMass(DefaultCharacterMassKg);
        SetLockRotation(true);
        SetCapsuleCollider(colliderRadius, colliderCylHeight, colliderOffset);

        SynchroniseTransforms();
    }

    void Character::Update(float deltaTime)
    {
        RigidBody::Update(deltaTime);
        SynchroniseTransforms();
    }

    void Character::ResetInputState() noexcept
    {
        m_hasLastMousePos = false;
    }

    void Character::ProcessPlayerInput(float deltaTime, bool isInputActive)
    {
        if (!isInputActive)
        {
            SetHorizontalSpeed(Vec3D{ 0.0, 0.0, 0.0 });
            m_hasLastMousePos = false;
            return;
        }

        const double dt = static_cast<double>(deltaTime);
        POINT cursorPos{};
        if (GetCursorPos(&cursorPos))
        {
            if (m_hasLastMousePos)
            {
                const long deltaX = cursorPos.x - m_lastMouseX;
                const long deltaY = cursorPos.y - m_lastMouseY;

                if (deltaX != 0 || deltaY != 0)
                {
                    const double deltaYaw   = static_cast<double>(deltaX) * MouseSensitivity * dt;
                    const double deltaPitch = -static_cast<double>(deltaY) * MouseSensitivity * dt;

                    const double newYaw   = m_yaw + deltaYaw;
                    const double newPitch = std::clamp(m_pitch + deltaPitch, MinPitch, MaxPitch);
                    SetOrientation(newYaw, newPitch);
                }
            }

            m_lastMouseX      = cursorPos.x;
            m_lastMouseY      = cursorPos.y;
            m_hasLastMousePos = true;
        }

        const Vec3D walkForward = GetWalkForward();
        const Vec3D walkRight   = GetWalkRight();

        Vec3D moveDir(0.0, 0.0, 0.0);
        if (GetAsyncKeyState('W') & 0x8000)
        {
            moveDir += walkForward;
        }
        if (GetAsyncKeyState('S') & 0x8000)
        {
            moveDir -= walkForward;
        }
        if (GetAsyncKeyState('D') & 0x8000)
        {
            moveDir += walkRight;
        }
        if (GetAsyncKeyState('A') & 0x8000)
        {
            moveDir -= walkRight;
        }

        if (moveDir.LengthSquared() > 0.0)
        {
            const double currentSpeed  = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? (WalkSpeed * SprintMultiplier) : WalkSpeed;
            const Vec3D  horizVelocity = moveDir.Normalised() * currentSpeed;
            SetHorizontalSpeed(horizVelocity);
        }
        else
        {
            SetHorizontalSpeed(Vec3D{ 0.0, 0.0, 0.0 });
        }
    }

    void Character::SetPosition(const Vec3D& position)
    {
        RigidBody::SetPosition(position);
        SynchroniseTransforms();
    }

    void Character::SetWorldMatrix(const Mat4x4D& worldMatrix)
    {
        RigidBody::SetWorldMatrix(worldMatrix);
        m_yaw = m_localMatrix.GetEulerAngles().y;
        SynchroniseHeadAndCamera();
    }

    void Character::SetHeadPivotHeight(double height) noexcept
    {
        m_headPivotHeight = height;
        SynchroniseTransforms();
    }

    void Character::SetEyeDistance(double distance) noexcept
    {
        m_eyeDistance = distance;
        SynchroniseTransforms();
    }

    void Character::SetEyeOffset(const Vec3D& offset) noexcept
    {
        m_eyeOffset = offset;
        m_headPivotHeight = offset.y;
        m_eyeDistance = std::abs(offset.z);
        SynchroniseTransforms();
    }

    void Character::SetYaw(double yaw) noexcept
    {
        m_yaw = std::fmod(yaw, Maths::TwoPi<double>);
        if (m_yaw < 0.0)
        {
            m_yaw += Maths::TwoPi<double>;
        }
        SynchroniseTransforms();
    }

    void Character::SetPitch(double pitch) noexcept
    {
        m_pitch = pitch;
        SynchroniseTransforms();
    }

    void Character::SetOrientation(double yaw, double pitch) noexcept
    {
        m_yaw = std::fmod(yaw, Maths::TwoPi<double>);
        if (m_yaw < 0.0)
        {
            m_yaw += Maths::TwoPi<double>;
        }
        m_pitch = pitch;
        SynchroniseTransforms();
    }

    void Character::Rotate(double deltaYaw, double deltaPitch) noexcept
    {
        SetOrientation(m_yaw + deltaYaw, m_pitch + deltaPitch);
    }

    void Character::SetHorizontalSpeed(const Vec3D& horizontalSpeed) noexcept
    {
        if (IsOperatingInLocalFrame())
        {
            m_localLinearVelocity.x = horizontalSpeed.x;
            m_localLinearVelocity.z = horizontalSpeed.z;
            RefreshWorldVelocitiesFromLocalFrame();
        }
        else
        {
            m_worldVelocity.x = horizontalSpeed.x;
            m_worldVelocity.z = horizontalSpeed.z;
        }
    }

    Maths::Vec3D Character::GetHorizontalSpeed() const noexcept
    {
        if (IsOperatingInLocalFrame())
        {
            return Vec3D(m_localLinearVelocity.x, 0.0, m_localLinearVelocity.z);
        }
        return Vec3D(m_worldVelocity.x, 0.0, m_worldVelocity.z);
    }

    Maths::Vec3D Character::GetWalkForward() const noexcept
    {
        const QuatD bodyQuat = QuatD::FromAxisAngle(Vec3D::Up(), m_yaw);
        return bodyQuat.Rotate(Vec3D::Forward());
    }

    Maths::Vec3D Character::GetWalkRight() const noexcept
    {
        const QuatD bodyQuat = QuatD::FromAxisAngle(Vec3D::Up(), m_yaw);
        return bodyQuat.Rotate(Vec3D::Right());
    }

    Maths::Mat4x4D Character::GetEyeTransform() const noexcept
    {
        if (m_camera)
        {
            return m_camera->GetViewMatrix().Inverted();
        }
        return m_headTransform;
    }

    Maths::Vec3D Character::GetHeadPosition() const noexcept
    {
        return m_headTransform.GetTranslation();
    }

    Maths::Vec3D Character::GetEyePosition() const noexcept
    {
        if (m_camera)
        {
            return m_camera->GetPosition();
        }
        return GetHeadPosition();
    }

    void Character::OnWorldTransformUpdated() noexcept
    {
        RigidBody::OnWorldTransformUpdated();
        SynchroniseHeadAndCamera();
    }

    void Character::SynchroniseTransforms() noexcept
    {
        if (IsOperatingInLocalFrame())
        {
            m_localOrientation = QuatD::FromAxisAngle(Vec3D::Up(), m_yaw);
            SynchroniseLocalMatrixFromOrientation(GetLocalPosition());
            RecomputeWorldFromParent();
            return;
        }

        m_orientation = QuatD::FromAxisAngle(Vec3D::Up(), m_yaw);
        SynchroniseWorldMatrixFromOrientation(GetPosition());
    }

    void Character::SynchroniseHeadAndCamera() noexcept
    {
        const QuatD localHeadQuat = QuatD::FromEulerAngles(m_pitch, m_yaw, 0.0);
        QuatD worldHeadQuat       = localHeadQuat;
        Vec3D worldBodyUp         = Vec3D::Up();

        if (const Base* parent = GetParentRaw(); parent != nullptr && m_useLocalReferenceFrame)
        {
            constexpr double minAxisLen   = 1e-6;
            const Mat4x4D& parentWorld    = parent->GetWorldMatrix();
            const Vec3D r0(parentWorld.m[0][0], parentWorld.m[0][1], parentWorld.m[0][2]);
            const Vec3D r1(parentWorld.m[1][0], parentWorld.m[1][1], parentWorld.m[1][2]);
            const Vec3D r2(parentWorld.m[2][0], parentWorld.m[2][1], parentWorld.m[2][2]);
            const Vec3D u0 = r0 / std::max(r0.Length(), minAxisLen);
            const Vec3D u1 = r1 / std::max(r1.Length(), minAxisLen);
            const Vec3D u2 = r2 / std::max(r2.Length(), minAxisLen);
            const Maths::Mat3x3D parentPureRot(
                u0.x, u0.y, u0.z,
                u1.x, u1.y, u1.z,
                u2.x, u2.y, u2.z
            );
            const QuatD parentOrient = QuatD::FromRotationMatrix(parentPureRot).Normalised();
            worldHeadQuat = (parentOrient * localHeadQuat).Normalised();
            worldBodyUp   = parentOrient.Rotate(Vec3D::Up());
        }

        const Vec3D headOffsetFromBody = worldBodyUp * m_headPivotHeight;
        const Vec3D headPivotWorld     = GetPosition() + headOffsetFromBody;
        m_headTransform = worldHeadQuat.ToRotationMatrix4x4();
        m_headTransform.SetTranslation(headPivotWorld);

        if (!m_camera)
        {
            return;
        }

        const Vec3D worldForward      = worldHeadQuat.Rotate(Vec3D::Forward());
        const Vec3D worldCameraUp     = worldHeadQuat.Rotate(Vec3D::Up());
        const Vec3D eyeOffsetFromBody = headOffsetFromBody + worldForward * m_eyeDistance;
        const Vec3D eyePosition       = GetPosition() + eyeOffsetFromBody;

        if (HasParent())
        {
            m_camera->SetReferenceAnchor(this, eyeOffsetFromBody);
        }
        else
        {
            m_camera->ClearReferenceAnchor();
        }

        m_camera->SetLookDirection(eyePosition, worldForward, worldCameraUp);
    }
}

