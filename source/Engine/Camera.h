// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Base.h"

namespace Sandbox3D::Engine
{
    using Maths::Vec3D;
    using Maths::Mat4x4D;
    using Maths::Mat4x4;

    // High-precision camera system implementing dual-tier coordinates and LCA hierarchy-aware camera-relative MVP evaluation
    class Camera final : public Base
    {
    public:
        explicit Camera(std::string_view name = "Camera");
        ~Camera() override = default;

        // Core polymorphic update loop implementation
        void Update(float deltaTime) override;
        [[nodiscard]] std::string_view GetTypeName() const noexcept override { return "Camera"; }

        // Position configuration overrides
        void SetPosition(const Vec3D& position) override;

        // View configuration (SetLookDirection avoids target-subtraction precision loss at outer-solar-system distances)
        void SetLookAt(const Vec3D& position, const Vec3D& target, const Vec3D& up = Vec3D::Up()) noexcept;
        void SetLookDirection(const Vec3D& position, const Vec3D& forwardDirection, const Vec3D& up = Vec3D::Up()) noexcept;

        // Optional hierarchy anchor (e.g. host Character) used to cancel shared parent astronomical translations
        void SetReferenceAnchor(const Base* anchor, const Vec3D& worldOffsetFromAnchor = Vec3D::Zero()) noexcept;
        void ClearReferenceAnchor() noexcept;
        [[nodiscard]] const Base* GetReferenceAnchor() const noexcept { return m_referenceAnchor; }

        // Projection configuration
        void SetPerspective(float fovYRadians, float aspectRatio, float nearZ = 0.1f, float farZ = 30000.0f) noexcept;
        void SetOrthographic(float width, float height, float nearZ = 0.1f, float farZ = 30000.0f) noexcept;
        void UpdateAspectRatio(float aspectRatio) noexcept;

        // Accessors
        [[nodiscard]] const Vec3D& GetTarget() const noexcept { return m_target; }
        [[nodiscard]] const Vec3D& GetForwardDirection() const noexcept { return m_forwardDirection; }
        [[nodiscard]] const Vec3D& GetUp() const noexcept { return m_up; }
        [[nodiscard]] float GetFovY() const noexcept { return m_fovY; }
        [[nodiscard]] float GetAspectRatio() const noexcept { return m_aspectRatio; }
        [[nodiscard]] float GetNearZ() const noexcept { return m_nearZ; }
        [[nodiscard]] float GetFarZ() const noexcept { return m_farZ; }
        [[nodiscard]] bool IsPerspective() const noexcept { return m_isPerspective; }
        [[nodiscard]] float GetOrthoWidth() const noexcept { return m_orthoWidth; }
        [[nodiscard]] float GetOrthoHeight() const noexcept { return m_orthoHeight; }
        [[nodiscard]] const Mat4x4D& GetViewMatrix() const noexcept { return m_viewMatrix; }
        [[nodiscard]] const Mat4x4& GetProjectionMatrix() const noexcept { return m_projectionMatrix; }

        // Evaluates camera-relative Model-View-Projection and World matrices (RenderItem overloads cancel shared parent translations)
        [[nodiscard]] Vec3D CalculateRelativePosition(const Base& entity) const noexcept;
        [[nodiscard]] Mat4x4 CalculateCameraRelativeMVP(const Mat4x4D& worldMatrix) const noexcept;
        [[nodiscard]] Mat4x4 CalculateCameraRelativeWorld(const Mat4x4D& worldMatrix) const noexcept;
        [[nodiscard]] Mat4x4 CalculateCameraRelativeMVP(const Renderer::RenderItem& item) const noexcept;
        [[nodiscard]] Mat4x4 CalculateCameraRelativeWorld(const Renderer::RenderItem& item) const noexcept;

        // Bounding frustum extraction for spatial culling
        [[nodiscard]] Maths::BoundingFrustum GetFrustum() const noexcept;
        [[nodiscard]] Maths::BoundingFrustumD GetFrustumD() const noexcept;

    protected:
        void OnWorldTransformUpdated() noexcept override;

    private:
        [[nodiscard]] Vec3D ComputeCameraRelativeTranslation(const Renderer::RenderItem& item) const noexcept;
        void RecalculateViewMatrix() noexcept;

    private:
        Vec3D       m_target{ 0.0, 0.0, 0.0 };
        Vec3D       m_forwardDirection{ 0.0, 0.0, 1.0 };
        Vec3D       m_up{ 0.0, 1.0, 0.0 };
        const Base* m_referenceAnchor{ nullptr };
        Vec3D       m_anchorWorldOffset{ 0.0, 0.0, 0.0 };

        Mat4x4D     m_viewMatrix{ Mat4x4D::Identity() };
        Mat4x4      m_projectionMatrix{ Mat4x4::Identity() };

        float       m_fovY{ Maths::ToRadians(60.0f) };
        float       m_aspectRatio{ 16.0f / 9.0f };
        float       m_nearZ{ 0.1f };
        float       m_farZ{ 30000.0f };
        float       m_orthoWidth{ 16.0f };
        float       m_orthoHeight{ 9.0f };
        bool        m_isPerspective{ true };
        bool        m_useDirectionMode{ false };
    };
}
