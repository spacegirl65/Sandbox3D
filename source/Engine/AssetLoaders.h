// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AssetUploadContext.h"
#include "MappedFile.h"
#include "Renderer/Material.h"
#include "Renderer/Mesh.h"
#include "Renderer/Shader.h"
#include "Renderer/Texture.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Sandbox3D::Engine
{
    // Operating mode governing whether Engine::Assets resolves loose workspace files or packed .3da archives
    enum class AssetOperatingMode : uint8_t
    {
        Editor   = 0,
        Exported = 1
    };

    // Move-only zero-copy byte view wrapping either a memory-mapped loose file or a mounted .3da archive slice
    class BinaryAsset final
    {
    public:
        BinaryAsset() noexcept = default;
        ~BinaryAsset() noexcept = default;

        BinaryAsset(const BinaryAsset&) = delete;
        BinaryAsset& operator=(const BinaryAsset&) = delete;
        BinaryAsset(BinaryAsset&&) noexcept = default;
        BinaryAsset& operator=(BinaryAsset&&) noexcept = default;

        [[nodiscard]] static BinaryAsset FromMappedFile(MappedFile&& mapped) noexcept
        {
            BinaryAsset asset;
            asset.m_mappedFile = std::move(mapped);
            asset.m_archiveSlice = asset.m_mappedFile.Bytes();
            return asset;
        }

        [[nodiscard]] static BinaryAsset FromArchiveSlice(std::span<const std::byte> slice) noexcept
        {
            BinaryAsset asset;
            asset.m_archiveSlice = slice;
            return asset;
        }

        [[nodiscard]] std::span<const std::byte> Bytes() const noexcept
        {
            return m_mappedFile.IsOpen() ? m_mappedFile.Bytes() : m_archiveSlice;
        }

        [[nodiscard]] size_t Size() const noexcept { return Bytes().size(); }
        [[nodiscard]] bool IsEmpty() const noexcept { return Bytes().empty(); }

    private:
        MappedFile                 m_mappedFile;
        std::span<const std::byte> m_archiveSlice;
    };

    // Contextual services provided to static AssetLoader<T> specialisations during deserialisation
    struct AssetLoadContext
    {
        ID3D12Device*         device{ nullptr };
        AssetUploadContext*   uploadContext{ nullptr };
        AssetOperatingMode    mode{ AssetOperatingMode::Editor };
        std::filesystem::path diskPath;
    };

    // Primary template specialised per runtime asset type for static compile-time dispatch
    template<typename T>
    struct AssetLoader;

    // C++20/23 concept enforcing move-only ownership and zero-copy byte-span deserialisation without virtual dispatch
    template<typename T>
    concept AssetType = std::movable<T> && requires(
        const AssetLoadContext& context,
        std::span<const std::byte> bytes,
        std::string_view canonicalPath)
    {
        { AssetLoader<T>::Load(context, bytes, canonicalPath) } -> std::same_as<std::optional<T>>;
    };

    // Formats a deterministic shader lookup key combining canonical shader path, entry point, and stage
    [[nodiscard]] std::string FormatShaderAssetKey(
        std::string_view shaderPath,
        std::string_view entryPoint,
        Renderer::ShaderStage stage
    );

    template<>
    struct AssetLoader<Renderer::Mesh>
    {
        [[nodiscard]] static std::optional<Renderer::Mesh> Load(
            const AssetLoadContext& context,
            std::span<const std::byte> bytes,
            std::string_view canonicalPath
        );
    };

    template<>
    struct AssetLoader<Renderer::Texture>
    {
        [[nodiscard]] static std::optional<Renderer::Texture> Load(
            const AssetLoadContext& context,
            std::span<const std::byte> bytes,
            std::string_view canonicalPath
        );
    };

    template<>
    struct AssetLoader<Renderer::Material>
    {
        [[nodiscard]] static std::optional<Renderer::Material> Load(
            const AssetLoadContext& context,
            std::span<const std::byte> bytes,
            std::string_view canonicalPath
        );
    };

    template<>
    struct AssetLoader<Renderer::Shader>
    {
        [[nodiscard]] static std::optional<Renderer::Shader> Load(
            const AssetLoadContext& context,
            std::span<const std::byte> bytes,
            std::string_view canonicalPath
        );
    };

    static_assert(AssetType<Renderer::Mesh>);
    static_assert(AssetType<Renderer::Texture>);
    static_assert(AssetType<Renderer::Material>);
    static_assert(AssetType<Renderer::Shader>);
}
