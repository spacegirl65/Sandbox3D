// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Base.h"

#include <algorithm>
#include <atomic>

namespace Sandbox3D::Engine
{
    namespace
    {
        // Computes childWorld * parentWorld^-1 using block-affine inversion so large astronomical parent translations cancel cleanly
        [[nodiscard]] Maths::Mat4x4D ComputeAffineLocalFromWorld(
            const Maths::Mat4x4D& childWorld,
            const Maths::Mat4x4D& parentWorld
        ) noexcept
        {
            const Maths::Mat3x3D parentLinearInv = parentWorld.GetRotationMatrix().Inverted();
            const Maths::Mat3x3D localLinear     = childWorld.GetRotationMatrix() * parentLinearInv;
            const Maths::Vec3D   worldDelta      = childWorld.GetTranslation() - parentWorld.GetTranslation();
            const Maths::Vec3D   localPos        = parentLinearInv.TransformVector(worldDelta);

            return Maths::Mat4x4D(
                localLinear.m[0][0], localLinear.m[0][1], localLinear.m[0][2], 0.0,
                localLinear.m[1][0], localLinear.m[1][1], localLinear.m[1][2], 0.0,
                localLinear.m[2][0], localLinear.m[2][1], localLinear.m[2][2], 0.0,
                localPos.x,          localPos.y,          localPos.z,          1.0
            );
        }
    }

    Base::Base(std::string_view name)
        : m_name(name)
    {
    }

    Base::~Base()
    {
        for (const auto& child : m_children)
        {
            if (child && child->m_parentRaw == this)
            {
                child->m_parent.reset();
                child->m_parentRaw = nullptr;
            }
        }
    }

    Base::Base(Base&& other) noexcept
        : m_id(other.m_id)
        , m_name(std::move(other.m_name))
        , m_isActive(other.m_isActive)
        , m_isVisible(other.m_isVisible)
        , m_localMatrix(other.m_localMatrix)
        , m_worldMatrix(other.m_worldMatrix)
        , m_parent(std::move(other.m_parent))
        , m_parentRaw(other.m_parentRaw)
        , m_children(std::move(other.m_children))
    {
        other.m_parentRaw = nullptr;
        for (const auto& child : m_children)
        {
            if (child)
            {
                child->m_parentRaw = this;
            }
        }
    }

    Base& Base::operator=(Base&& other) noexcept
    {
        if (this != &other)
        {
            for (const auto& child : m_children)
            {
                if (child && child->m_parentRaw == this)
                {
                    child->m_parent.reset();
                    child->m_parentRaw = nullptr;
                }
            }

            m_id          = other.m_id;
            m_name        = std::move(other.m_name);
            m_isActive    = other.m_isActive;
            m_isVisible   = other.m_isVisible;
            m_localMatrix = other.m_localMatrix;
            m_worldMatrix = other.m_worldMatrix;
            m_parent      = std::move(other.m_parent);
            m_parentRaw   = other.m_parentRaw;
            m_children    = std::move(other.m_children);
            other.m_parentRaw = nullptr;

            for (const auto& child : m_children)
            {
                if (child)
                {
                    child->m_parentRaw = this;
                }
            }
        }
        return *this;
    }

    uint32_t Base::GenerateNextId() noexcept
    {
        static std::atomic<uint32_t> s_nextId{ 1 };
        return s_nextId.fetch_add(1, std::memory_order_relaxed);
    }

    void Base::Update(const UpdateContext& context)
    {
        Update(context.deltaTime);
        Tick(context.deltaTime);

        if (context.EveryOtherTick())
        {
            TickSemiFixed(context.deltaTime * 2.0f);
        }

        if (context.Every10Ticks())
        {
            TickSlow(context.deltaTime * 10.0f);
        }
    }

    void Base::Update([[maybe_unused]] float deltaTime)
    {
    }

    void Base::Tick([[maybe_unused]] float deltaTime)
    {
    }

    void Base::TickSemiFixed([[maybe_unused]] float deltaTime)
    {
    }

    void Base::TickSlow([[maybe_unused]] float deltaTime)
    {
    }

    void Base::SetPosition(const Maths::Vec3D& position)
    {
        if (m_parentRaw)
        {
            const Maths::Mat4x4D& parentWorld    = m_parentRaw->GetWorldMatrix();
            const Maths::Mat3x3D parentLinearInv = parentWorld.GetRotationMatrix().Inverted();
            const Maths::Vec3D   localPos        = parentLinearInv.TransformVector(position - parentWorld.GetTranslation());
            m_localMatrix.SetTranslation(localPos);
            m_worldMatrix = m_localMatrix * parentWorld;
        }
        else
        {
            m_localMatrix.SetTranslation(position);
            m_worldMatrix.SetTranslation(position);
        }

        OnWorldTransformUpdated();
        PropagateTransformToChildren();
    }

    void Base::SetWorldMatrix(const Maths::Mat4x4D& worldMatrix)
    {
        m_worldMatrix = worldMatrix;
        if (m_parentRaw)
        {
            m_localMatrix = ComputeAffineLocalFromWorld(worldMatrix, m_parentRaw->GetWorldMatrix());
        }
        else
        {
            m_localMatrix = worldMatrix;
        }

        OnWorldTransformUpdated();
        PropagateTransformToChildren();
    }

    void Base::SetLocalPosition(const Maths::Vec3D& localPosition)
    {
        m_localMatrix.SetTranslation(localPosition);
        RecomputeWorldFromParent();
    }

    void Base::SetLocalMatrix(const Maths::Mat4x4D& localMatrix)
    {
        m_localMatrix = localMatrix;
        RecomputeWorldFromParent();
    }

    void Base::RecomputeWorldFromParent() noexcept
    {
        if (m_parentRaw)
        {
            m_worldMatrix = m_localMatrix * m_parentRaw->GetWorldMatrix();
        }
        else
        {
            m_worldMatrix = m_localMatrix;
        }

        OnWorldTransformUpdated();
        PropagateTransformToChildren();
    }

    void Base::PropagateTransformToChildren() noexcept
    {
        for (const auto& child : m_children)
        {
            if (child)
            {
                child->RecomputeWorldFromParent();
            }
        }
    }

    void Base::SetParent(const std::shared_ptr<Base>& child, const std::shared_ptr<Base>& parent, bool keepWorldTransform)
    {
        if (!child || child == parent)
        {
            return;
        }

        // Prevent cycles by rejecting descendants of child as its parent
        for (auto ancestor = parent; ancestor; ancestor = ancestor->GetParent())
        {
            if (ancestor == child)
            {
                return;
            }
        }

        auto currentParent = child->m_parent.lock();
        if (currentParent == parent)
        {
            return;
        }

        const Maths::Mat4x4D preservedWorld = child->GetWorldMatrix();

        if (currentParent)
        {
            std::erase(currentParent->m_children, child);
        }

        child->m_parent    = parent;
        child->m_parentRaw = parent.get();
        if (parent)
        {
            if (std::find(parent->m_children.begin(), parent->m_children.end(), child) == parent->m_children.end())
            {
                parent->m_children.push_back(child);
            }
        }

        if (keepWorldTransform)
        {
            child->SetWorldMatrix(preservedWorld);
        }
        else
        {
            child->RecomputeWorldFromParent();
        }
    }

    const Base* Base::FindLowestCommonAncestor(const Base* a, const Base* b) noexcept
    {
        if (!a || !b)
        {
            return nullptr;
        }
        if (a == b)
        {
            return a;
        }

        constexpr size_t inlineChainCapacity = 16;
        const Base* chainA[inlineChainCapacity]{};
        size_t countA = 0;

        for (const Base* curr = a; curr != nullptr && countA < inlineChainCapacity; curr = curr->m_parentRaw)
        {
            chainA[countA++] = curr;
        }

        for (const Base* curr = b; curr != nullptr; curr = curr->m_parentRaw)
        {
            for (size_t i = 0; i < countA; ++i)
            {
                if (chainA[i] == curr)
                {
                    return curr;
                }
            }
        }

        return nullptr;
    }

    Maths::Mat4x4D Base::ComputeTransformRelativeTo(const Base* ancestor) const noexcept
    {
        if (this == ancestor)
        {
            return Maths::Mat4x4D::Identity();
        }

        Maths::Mat4x4D accumulated = m_localMatrix;
        const Base* currParent = m_parentRaw;
        while (currParent && currParent != ancestor)
        {
            accumulated = accumulated * currParent->m_localMatrix;
            currParent = currParent->m_parentRaw;
        }

        if (ancestor != nullptr && currParent != ancestor)
        {
            return ComputeAffineLocalFromWorld(m_worldMatrix, ancestor->m_worldMatrix);
        }

        return accumulated;
    }

    Maths::Vec3D Base::ComputeRelativeWorldOffset(const Base& target, const Base& reference) noexcept
    {
        if (&target == &reference)
        {
            return Maths::Vec3D::Zero();
        }

        if (const Base* lca = FindLowestCommonAncestor(&target, &reference))
        {
            const Maths::Vec3D targetInLca = target.ComputeTransformRelativeTo(lca).GetTranslation();
            const Maths::Vec3D refInLca    = reference.ComputeTransformRelativeTo(lca).GetTranslation();
            const Maths::Vec3D localDelta  = targetInLca - refInLca;
            return lca->GetWorldMatrix().TransformDirection(localDelta);
        }

        return target.GetPosition() - reference.GetPosition();
    }
}
