// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Camera.h"

namespace Sandbox3D::Engine
{
    Camera::Camera(std::string_view name)
        : Base(name)
    {
        SetPosition(Vec3D(0.0, 0.0, -2.5));
        SetPerspective(m_fovY, m_aspectRatio, m_nearZ, m_farZ);
    }

    void Camera::Update([[maybe_unused]] float deltaTime)
    {
        RecalculateViewMatrix();
    }

    void Camera::SetPosition(const Vec3D& position)
    {
        Base::SetPosition(position);
        RecalculateViewMatrix();
    }

    void Camera::SetLookAt(const Vec3D& position, const Vec3D& target, const Vec3D& up) noexcept
    {
        m_useDirectionMode = false;
        m_target           = target;
        m_up               = up;
        const Vec3D dir    = (target - position).Normalised();
        if (!dir.IsZero())
        {
            m_forwardDirection = dir;
        }
        Base::SetPosition(position);
        RecalculateViewMatrix();
    }

    void Camera::SetLookDirection(const Vec3D& position, const Vec3D& forwardDirection, const Vec3D& up) noexcept
    {
        m_useDirectionMode = true;
        const Vec3D unitDir = forwardDirection.Normalised();
        m_forwardDirection  = unitDir.IsZero() ? Vec3D::Forward() : unitDir;
        m_up                = up;
        m_target            = position + m_forwardDirection;
        Base::SetPosition(position);
        RecalculateViewMatrix();
    }

    void Camera::SetReferenceAnchor(const Base* anchor, const Vec3D& worldOffsetFromAnchor) noexcept
    {
        m_referenceAnchor   = anchor;
        m_anchorWorldOffset = worldOffsetFromAnchor;
    }

    void Camera::ClearReferenceAnchor() noexcept
    {
        m_referenceAnchor   = nullptr;
        m_anchorWorldOffset = Vec3D::Zero();
    }

    void Camera::SetPerspective(float fovYRadians, float aspectRatio, float nearZ, float farZ) noexcept
    {
        m_fovY          = fovYRadians;
        m_aspectRatio   = aspectRatio;
        m_nearZ         = nearZ;
        m_farZ          = farZ;
        m_isPerspective = true;

        m_projectionMatrix = Mat4x4::Perspective(m_fovY, m_aspectRatio, m_nearZ, m_farZ);
    }

    void Camera::SetOrthographic(float width, float height, float nearZ, float farZ) noexcept
    {
        m_orthoWidth    = width;
        m_orthoHeight   = height;
        m_nearZ         = nearZ;
        m_farZ          = farZ;
        m_isPerspective = false;

        m_projectionMatrix = Mat4x4::Orthographic(width, height, m_nearZ, m_farZ);
    }

    void Camera::UpdateAspectRatio(float aspectRatio) noexcept
    {
        if (aspectRatio > 0.0f)
        {
            m_aspectRatio = aspectRatio;
            if (m_isPerspective)
            {
                m_projectionMatrix = Mat4x4::Perspective(m_fovY, m_aspectRatio, m_nearZ, m_farZ);
            }
        }
    }

    Vec3D Camera::CalculateRelativePosition(const Base& entity) const noexcept
    {
        const Base* cameraNode   = m_referenceAnchor ? m_referenceAnchor : (HasParent() ? this : nullptr);
        const Vec3D anchorOffset = m_referenceAnchor ? m_anchorWorldOffset : Vec3D::Zero();

        if (cameraNode != nullptr && Base::FindLowestCommonAncestor(&entity, cameraNode) != nullptr)
        {
            return Base::ComputeRelativeWorldOffset(entity, *cameraNode) - anchorOffset;
        }

        return entity.GetPosition() - GetPosition();
    }

    Mat4x4 Camera::CalculateCameraRelativeMVP(const Mat4x4D& worldMatrix) const noexcept
    {
        const Mat4x4 modelView = Mat4x4D::CreateCameraRelativeModelView(worldMatrix, GetPosition(), m_viewMatrix);
        return modelView * m_projectionMatrix;
    }

    Mat4x4 Camera::CalculateCameraRelativeWorld(const Mat4x4D& worldMatrix) const noexcept
    {
        return Mat4x4D::CreateCameraRelativeWorld(worldMatrix, GetPosition());
    }

    Mat4x4 Camera::CalculateCameraRelativeMVP(const Renderer::RenderItem& item) const noexcept
    {
        const Vec3D relativeTranslation = ComputeCameraRelativeTranslation(item);
        const Mat4x4 modelView = Mat4x4D::CreateCameraRelativeModelViewFromOffset(item.worldMatrix, relativeTranslation, m_viewMatrix);
        return modelView * m_projectionMatrix;
    }

    Mat4x4 Camera::CalculateCameraRelativeWorld(const Renderer::RenderItem& item) const noexcept
    {
        const Vec3D relativeTranslation = ComputeCameraRelativeTranslation(item);
        return Mat4x4D::CreateCameraRelativeWorldFromOffset(item.worldMatrix, relativeTranslation);
    }

    void Camera::OnWorldTransformUpdated() noexcept
    {
        RecalculateViewMatrix();
    }

    Vec3D Camera::ComputeCameraRelativeTranslation(const Renderer::RenderItem& item) const noexcept
    {
        if (item.owner != nullptr)
        {
            const Vec3D ownerRelative = CalculateRelativePosition(*item.owner);
            const Vec3D subPartOffset = item.worldMatrix.GetTranslation() - item.owner->GetPosition();
            return ownerRelative + subPartOffset;
        }

        return item.worldMatrix.GetTranslation() - GetPosition();
    }

    void Camera::RecalculateViewMatrix() noexcept
    {
        if (m_useDirectionMode)
        {
            m_viewMatrix = Mat4x4D::LookTo(GetPosition(), m_forwardDirection, m_up);
        }
        else
        {
            m_viewMatrix = Mat4x4D::LookAt(GetPosition(), m_target, m_up);
        }
    }

    Maths::BoundingFrustum Camera::GetFrustum() const noexcept
    {
        const Mat4x4 view32(m_viewMatrix);
        const Mat4x4 viewProj = view32 * m_projectionMatrix;
        return Maths::BoundingFrustum(viewProj);
    }

    Maths::BoundingFrustumD Camera::GetFrustumD() const noexcept
    {
        const Mat4x4D proj64(m_projectionMatrix);
        const Mat4x4D viewProj = m_viewMatrix * proj64;
        return Maths::BoundingFrustumD(viewProj);
    }
}
