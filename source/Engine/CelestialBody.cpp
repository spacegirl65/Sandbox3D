// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "CelestialBody.h"
#include "Maths/OrbitalMechanics.h"
#include "Maths/PhysicalConstants.h"

#include <algorithm>
#include <cmath>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr double MinScaleComponent = 1e-6;

        [[nodiscard]] double NormaliseAngleTwoPi(double angleRadians) noexcept
        {
            double wrapped = std::fmod(angleRadians, Maths::TwoPi<double>);
            if (wrapped < 0.0)
            {
                wrapped += Maths::TwoPi<double>;
            }
            return wrapped;
        }

        [[nodiscard]] Maths::QuatD ExtractPureRotationQuatFromMatrix(const Maths::Mat4x4D& matrix) noexcept
        {
            const Maths::Vec3D row0(matrix.m[0][0], matrix.m[0][1], matrix.m[0][2]);
            const Maths::Vec3D row1(matrix.m[1][0], matrix.m[1][1], matrix.m[1][2]);
            const Maths::Vec3D row2(matrix.m[2][0], matrix.m[2][1], matrix.m[2][2]);

            const double sx = std::max(row0.Length(), MinScaleComponent);
            const double sy = std::max(row1.Length(), MinScaleComponent);
            const double sz = std::max(row2.Length(), MinScaleComponent);

            const Maths::Vec3D u0 = row0 / sx;
            const Maths::Vec3D u1 = row1 / sy;
            const Maths::Vec3D u2 = row2 / sz;

            const Maths::Mat3x3D pureRot(
                u0.x, u0.y, u0.z,
                u1.x, u1.y, u1.z,
                u2.x, u2.y, u2.z
            );
            return Maths::QuatD::FromRotationMatrix(pureRot).Normalised();
        }
    }

    CelestialBody::CelestialBody(std::string_view name)
        : Body(name)
    {
    }

    CelestialBody::CelestialBody(AssetHandle<Renderer::Mesh> meshHandle, std::string_view name)
        : Body(meshHandle, name)
    {
    }

    CelestialBody::CelestialBody(AssetHandle<Renderer::Mesh> meshHandle, AssetHandle<Material> materialHandle, std::string_view name)
        : Body(meshHandle, materialHandle, name)
    {
    }

    CelestialBody::CelestialBody(std::shared_ptr<Renderer::Mesh> mesh, std::string_view name)
        : Body(std::move(mesh), name)
    {
    }

    CelestialBody::CelestialBody(std::shared_ptr<Renderer::Mesh> mesh, std::shared_ptr<Material> material, std::string_view name)
        : Body(std::move(mesh), std::move(material), name)
    {
    }

    void CelestialBody::Update(float deltaTime)
    {
        Body::Update(deltaTime);

        const double dt = static_cast<double>(deltaTime);
        if (dt <= 0.0 || !m_axialRotationEnabled)
        {
            return;
        }

        const double angularSpeed = GetSiderealAngularSpeed();
        if (std::abs(angularSpeed) > 0.0)
        {
            m_rotationPhaseRadians = NormaliseAngleTwoPi(m_rotationPhaseRadians + angularSpeed * dt);
            SynchroniseLocalRotationTransform();
        }
    }

    void CelestialBody::SetWorldMatrix(const Maths::Mat4x4D& worldMatrix)
    {
        Body::SetWorldMatrix(worldMatrix);
    }

    void CelestialBody::SetLocalMatrix(const Maths::Mat4x4D& localMatrix)
    {
        Base::SetLocalMatrix(localMatrix);
    }

    void CelestialBody::SetMass(double massKg) noexcept
    {
        m_mass                   = std::max(0.0, massKg);
        m_gravitationalParameter = Maths::PhysicalConstants::GravitationalParameterFromMass(m_mass);
    }

    void CelestialBody::SetGravitationalParameter(double mu) noexcept
    {
        m_gravitationalParameter = std::max(0.0, mu);
        m_mass                   = Maths::PhysicalConstants::MassFromGravitationalParameter(m_gravitationalParameter);
    }

    void CelestialBody::SetMeanRadius(double radiusMetres) noexcept
    {
        m_meanRadius = std::max(MinPositiveRadiusMetres, radiusMetres);
    }

    double CelestialBody::GetSurfaceGravity() const noexcept
    {
        if (m_meanRadius <= 0.0 || m_gravitationalParameter <= 0.0)
        {
            return 0.0;
        }
        return m_gravitationalParameter / (m_meanRadius * m_meanRadius);
    }

    double CelestialBody::GetSurfaceEscapeSpeed() const noexcept
    {
        if (m_meanRadius <= 0.0 || m_gravitationalParameter <= 0.0)
        {
            return 0.0;
        }
        return std::sqrt((2.0 * m_gravitationalParameter) / m_meanRadius);
    }

    void CelestialBody::SetAxialTilt(double axialTiltRadians) noexcept
    {
        m_axialTiltRadians = axialTiltRadians;
        SynchroniseLocalRotationTransform();
    }

    void CelestialBody::SetSiderealRotationPeriod(double periodSeconds) noexcept
    {
        if (std::abs(periodSeconds) <= MinRotationPeriodSeconds)
        {
            m_siderealRotationPeriodSeconds = 0.0;
        }
        else
        {
            m_siderealRotationPeriodSeconds = periodSeconds;
        }
    }

    double CelestialBody::GetSiderealAngularSpeed() const noexcept
    {
        if (std::abs(m_siderealRotationPeriodSeconds) <= MinRotationPeriodSeconds)
        {
            return 0.0;
        }
        return Maths::TwoPi<double> / m_siderealRotationPeriodSeconds;
    }

    void CelestialBody::SetPrimeMeridianAtEpoch(double angleRadians) noexcept
    {
        m_primeMeridianAtEpochRadians = NormaliseAngleTwoPi(angleRadians);
    }

    void CelestialBody::SetRotationPhase(double angleRadians) noexcept
    {
        m_rotationPhaseRadians = NormaliseAngleTwoPi(angleRadians);
        SynchroniseLocalRotationTransform();
    }

    void CelestialBody::SetRotationAtEpoch(double epochSeconds) noexcept
    {
        const double angularSpeed = GetSiderealAngularSpeed();
        m_rotationPhaseRadians = NormaliseAngleTwoPi(m_primeMeridianAtEpochRadians + angularSpeed * epochSeconds);
        SynchroniseLocalRotationTransform();
    }

    Maths::QuatD CelestialBody::EvaluateLocalOrientation() const noexcept
    {
        const Maths::QuatD spinQuat = Maths::QuatD::FromAxisAngle(Maths::Vec3D::Up(), m_rotationPhaseRadians);
        const Maths::QuatD tiltQuat = Maths::QuatD::FromAxisAngle(Maths::Vec3D::Forward(), m_axialTiltRadians);
        return (tiltQuat * spinQuat).Normalised();
    }

    Maths::Vec3D CelestialBody::GetLocalSpinAxis() const noexcept
    {
        const Maths::QuatD tiltQuat = Maths::QuatD::FromAxisAngle(Maths::Vec3D::Forward(), m_axialTiltRadians);
        return tiltQuat.Rotate(Maths::Vec3D::Up()).Normalised();
    }

    Maths::Vec3D CelestialBody::GetWorldSpinAxis() const noexcept
    {
        const Maths::Vec3D localAxis = GetLocalSpinAxis();
        if (const Base* parent = GetParentRaw())
        {
            const Maths::QuatD parentOrient = ExtractPureRotationQuatFromMatrix(parent->GetWorldMatrix());
            return parentOrient.Rotate(localAxis).Normalised();
        }
        return localAxis;
    }

    Maths::Vec3D CelestialBody::GetFrameAngularVelocity() const noexcept
    {
        Maths::Vec3D worldOmega = Maths::Vec3D::Zero();
        if (m_axialRotationEnabled)
        {
            worldOmega = GetWorldSpinAxis() * GetSiderealAngularSpeed();
        }

        if (const Base* parent = GetParentRaw())
        {
            worldOmega += parent->GetFrameAngularVelocity();
        }
        return worldOmega;
    }

    void CelestialBody::SetSphereOfInfluenceRadius(double radiusMetres) noexcept
    {
        if (radiusMetres > 0.0)
        {
            m_sphereOfInfluenceOverride    = radiusMetres;
            m_hasSphereOfInfluenceOverride = true;
        }
        else
        {
            ClearSphereOfInfluenceOverride();
        }
    }

    void CelestialBody::ClearSphereOfInfluenceOverride() noexcept
    {
        m_sphereOfInfluenceOverride    = 0.0;
        m_hasSphereOfInfluenceOverride = false;
    }

    double CelestialBody::GetSphereOfInfluenceRadius() const noexcept
    {
        if (m_hasSphereOfInfluenceOverride)
        {
            return m_sphereOfInfluenceOverride;
        }

        double semiMajorAxis = 0.0;
        double eccentricity  = 0.0;
        double primaryMu     = 0.0;
        if (TryResolveOrbitalPrimaryParameters(semiMajorAxis, eccentricity, primaryMu))
        {
            if (m_gravitationalParameter <= 0.0)
            {
                return 0.0;
            }
            return Maths::OrbitalMechanics::ComputeLaplaceSphereRadius(
                semiMajorAxis,
                m_gravitationalParameter,
                primaryMu
            );
        }

        if (!HasParent() && !HasOrbitState() && m_gravitationalParameter > 0.0)
        {
            return std::numeric_limits<double>::infinity();
        }

        return 0.0;
    }

    double CelestialBody::GetHillSphereRadius() const noexcept
    {
        double semiMajorAxis = 0.0;
        double eccentricity  = 0.0;
        double primaryMu     = 0.0;
        if (TryResolveOrbitalPrimaryParameters(semiMajorAxis, eccentricity, primaryMu))
        {
            if (m_gravitationalParameter <= 0.0)
            {
                return 0.0;
            }
            const double periapsisDistance = semiMajorAxis * (1.0 - eccentricity);
            return Maths::OrbitalMechanics::ComputeHillSphereRadius(
                periapsisDistance,
                m_gravitationalParameter,
                primaryMu
            );
        }

        if (!HasParent() && !HasOrbitState() && m_gravitationalParameter > 0.0)
        {
            return std::numeric_limits<double>::infinity();
        }

        return 0.0;
    }

    bool CelestialBody::IsPointInsideSphereOfInfluence(const Maths::Vec3D& worldPoint) const noexcept
    {
        const double soiRadius = GetSphereOfInfluenceRadius();
        if (soiRadius <= 0.0)
        {
            return false;
        }
        if (!std::isfinite(soiRadius))
        {
            return true;
        }
        return (worldPoint - GetPosition()).LengthSquared() <= (soiRadius * soiRadius);
    }

    Maths::BoundingBoxD CelestialBody::GetWorldBoundingBox() const noexcept
    {
        if (m_collider || HasMesh())
        {
            return Body::GetWorldBoundingBox();
        }

        const Maths::Vec3D centre = GetPosition();
        const Maths::Vec3D radialExtent(m_meanRadius, m_meanRadius, m_meanRadius);
        return Maths::BoundingBoxD(centre - radialExtent, centre + radialExtent);
    }

    Maths::BoundingSphereD CelestialBody::GetWorldBoundingSphere() const noexcept
    {
        if (m_collider || HasMesh())
        {
            return Body::GetWorldBoundingSphere();
        }

        return Maths::BoundingSphereD(GetPosition(), m_meanRadius);
    }

    void CelestialBody::OnWorldTransformUpdated() noexcept
    {
        Body::OnWorldTransformUpdated();
        ExtractLocalScaleFromLocalMatrix();
    }

    void CelestialBody::SynchroniseLocalRotationTransform() noexcept
    {
        const Maths::Vec3D localPos    = GetLocalPosition();
        const Maths::QuatD localOrient = EvaluateLocalOrientation();
        m_localMatrix = Maths::Mat4x4D::Scale(m_localScale) * localOrient.ToRotationMatrix4x4();
        m_localMatrix.SetTranslation(localPos);
        RecomputeWorldFromParent();
    }

    void CelestialBody::ExtractLocalScaleFromLocalMatrix() noexcept
    {
        const Maths::Vec3D row0(m_localMatrix.m[0][0], m_localMatrix.m[0][1], m_localMatrix.m[0][2]);
        const Maths::Vec3D row1(m_localMatrix.m[1][0], m_localMatrix.m[1][1], m_localMatrix.m[1][2]);
        const Maths::Vec3D row2(m_localMatrix.m[2][0], m_localMatrix.m[2][1], m_localMatrix.m[2][2]);

        m_localScale = Maths::Vec3D(
            std::max(row0.Length(), MinScaleComponent),
            std::max(row1.Length(), MinScaleComponent),
            std::max(row2.Length(), MinScaleComponent)
        );
    }

    bool CelestialBody::TryResolveOrbitalPrimaryParameters(
        double& outSemiMajorAxis,
        double& outEccentricity,
        double& outPrimaryMu
    ) const noexcept
    {
        if (m_orbitState.has_value())
        {
            const auto& elements = m_orbitState->elements;
            double primaryMu     = elements.centralMu;
            if (primaryMu <= 0.0)
            {
                if (const auto orbitalParent = m_orbitState->parentBody.lock())
                {
                    if (const auto* parentCelestial = dynamic_cast<const CelestialBody*>(orbitalParent.get()))
                    {
                        primaryMu = parentCelestial->GetGravitationalParameter();
                    }
                }
            }

            if (elements.semiMajorAxis > 0.0 && primaryMu > 0.0)
            {
                outSemiMajorAxis = elements.semiMajorAxis;
                outEccentricity  = std::clamp(elements.eccentricity, 0.0, 0.999999);
                outPrimaryMu     = primaryMu;
                return true;
            }
        }

        if (const auto* parentCelestial = dynamic_cast<const CelestialBody*>(GetParentRaw()))
        {
            const double radialDistance = GetLocalPosition().Length();
            const double primaryMu      = parentCelestial->GetGravitationalParameter();
            if (radialDistance > 0.0 && primaryMu > 0.0)
            {
                outSemiMajorAxis = radialDistance;
                outEccentricity  = 0.0;
                outPrimaryMu     = primaryMu;
                return true;
            }
        }

        return false;
    }
}
