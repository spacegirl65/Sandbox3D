// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Mesh.h"
#include "Material.h"
#include "Engine/AssetHandle.h"
#include "Engine/Assets.h"
#include "Engine/LightChannel.h"
#include "Maths/Maths.h"

#include <memory>
#include <string>

namespace Sandbox3D::Engine
{
    class Base;
}

namespace Sandbox3D::Renderer
{
    using Engine::LightChannel;
    using Maths::Mat4x4D;
    using Maths::BoundingBox;

    // Direct3D 12 per-instance payload structure for batched and instanced drawing
    struct InstanceData
    {
        Maths::Mat4x4 cameraRelativeMVP{ Maths::Mat4x4::Identity() };
        Maths::Mat4x4 cameraRelativeWorld{ Maths::Mat4x4::Identity() };
        Maths::Vec4   colorTint{ Maths::Vec4::One() };
        union
        {
            Maths::Vec4 morphParams{ 0.0f, 0.0f, 0.0f, 0.0f };
            Maths::Vec4 materialParams;
        };
        uint32_t textureFlags{ 0u };
        uint32_t padding0{ 0u };
        uint32_t padding1{ 0u };
        uint32_t padding2{ 0u };
    };

    using GpuInstanceData = InstanceData;
    static_assert(sizeof(InstanceData) == 176, "InstanceData must be exactly 176 bytes");

    // Represents an active instance of a Mesh placed in the 3D world with a 64-bit transform
    struct RenderItem
    {
        Engine::AssetHandle<Mesh>     meshHandle{};
        Engine::AssetHandle<Material> materialHandle{};
        std::shared_ptr<Mesh>         mesh{};
        std::shared_ptr<Material>     material{};
        Mat4x4D                       worldMatrix{ Mat4x4D::Identity() };
        Maths::Vec4                   colorTint{ Maths::Vec4::One() };
        union
        {
            Maths::Vec4 morphParams{ 0.0f, 0.0f, 0.0f, 0.0f };
            Maths::Vec4 materialParams;
        };
        uint32_t                      lightChannels{ LightChannel::Default };
        bool                          isVisible{ true };
        std::string                   name{};
        const Engine::Base*           owner{ nullptr }; // Non-owning reference used for LCA camera-relative precision cancellation

        RenderItem() = default;

        RenderItem(Engine::AssetHandle<Mesh> mh, const Mat4x4D& wm = Mat4x4D::Identity(), bool visible = true, std::string n = {})
            : meshHandle(mh), materialHandle{}, worldMatrix(wm), colorTint(Maths::Vec4::One()), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        RenderItem(Engine::AssetHandle<Mesh> mh, Engine::AssetHandle<Material> matH, const Mat4x4D& wm = Mat4x4D::Identity(), bool visible = true, std::string n = {})
            : meshHandle(mh), materialHandle(matH), worldMatrix(wm), colorTint(Maths::Vec4::One()), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        RenderItem(Engine::AssetHandle<Mesh> mh, Engine::AssetHandle<Material> matH, const Mat4x4D& wm, const Maths::Vec4& tint, bool visible = true, std::string n = {})
            : meshHandle(mh), materialHandle(matH), worldMatrix(wm), colorTint(tint), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        RenderItem(std::shared_ptr<Mesh> m, const Mat4x4D& wm = Mat4x4D::Identity(), bool visible = true, std::string n = {})
            : mesh(std::move(m)), material(nullptr), worldMatrix(wm), colorTint(Maths::Vec4::One()), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        RenderItem(std::shared_ptr<Mesh> m, std::shared_ptr<Material> mat, const Mat4x4D& wm = Mat4x4D::Identity(), bool visible = true, std::string n = {})
            : mesh(std::move(m)), material(std::move(mat)), worldMatrix(wm), colorTint(Maths::Vec4::One()), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        RenderItem(std::shared_ptr<Mesh> m, std::shared_ptr<Material> mat, const Mat4x4D& wm, const Maths::Vec4& tint, bool visible = true, std::string n = {})
            : mesh(std::move(m)), material(std::move(mat)), worldMatrix(wm), colorTint(tint), lightChannels(LightChannel::Default), isVisible(visible), name(std::move(n))
        {
        }

        [[nodiscard]] const Mesh* ResolveMesh() const noexcept
        {
            if (meshHandle.IsValid())
            {
                if (const Mesh* resolved = Engine::Assets::TryGet(meshHandle))
                {
                    return resolved;
                }
            }
            return mesh.get();
        }

        [[nodiscard]] const Material* ResolveMaterial() const noexcept
        {
            if (materialHandle.IsValid())
            {
                if (const Material* resolved = Engine::Assets::TryGet(materialHandle))
                {
                    return resolved;
                }
            }
            return material.get();
        }

        [[nodiscard]] bool HasMesh() const noexcept
        {
            return ResolveMesh() != nullptr;
        }

        [[nodiscard]] BoundingBox GetWorldBoundingBox() const noexcept
        {
            const Mesh* resolvedMesh = ResolveMesh();
            if (!resolvedMesh)
            {
                return BoundingBox();
            }
            // Transform local bounding box by 32-bit cast of world matrix
            return resolvedMesh->GetBoundingBox().Transformed(Maths::Mat4x4(worldMatrix));
        }

        [[nodiscard]] Maths::BoundingBoxD GetWorldBoundingBoxD() const noexcept
        {
            const Mesh* resolvedMesh = ResolveMesh();
            if (!resolvedMesh)
            {
                return Maths::BoundingBoxD();
            }
            return Maths::BoundingBoxD(resolvedMesh->GetBoundingBox()).Transformed(worldMatrix);
        }

        [[nodiscard]] Maths::BoundingSphereD GetWorldBoundingSphereD() const noexcept
        {
            const Mesh* resolvedMesh = ResolveMesh();
            if (!resolvedMesh)
            {
                return Maths::BoundingSphereD();
            }
            return Maths::BoundingSphereD(resolvedMesh->GetBoundingSphere()).Transformed(worldMatrix);
        }
    };
}

