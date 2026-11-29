// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AssetArchive.h"
#include "AssetHandle.h"
#include "AssetId.h"
#include "AssetLoaders.h"
#include "AssetPool.h"
#include "AssetUploadContext.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Sandbox3D::Engine
{
    // Metadata record indexed for every discovered workspace asset or built-in procedural entry
    struct AssetDirectoryEntry
    {
        AssetId               id{};
        std::string           canonicalPath;
        std::filesystem::path diskPath;
        ArchiveCategory       category{ ArchiveCategory::Unknown };
        uint64_t              byteSize{ 0ull };
        bool                  isProcedural{ false };
    };

    // Static asset facade coordinating dual Editor/Exported resolution, zero-copy pools, GPU uploads, and live mutation
    class Assets final
    {
    public:
        Assets() = delete;

        // Auto-detects Editor mode when loose workspace resources exist, or Exported mode when .3da archives are present
        [[nodiscard]] static AssetOperatingMode DetectDefaultOperatingMode(
            const std::filesystem::path& rootDirectory = {}
        ) noexcept;

        // Initialises D3D12 upload tracking and mounts either loose workspace directories or .3da archives
        static void Initialise(
            ID3D12Device* device,
            ID3D12CommandQueue* commandQueue,
            AssetOperatingMode mode = AssetOperatingMode::Editor,
            const std::filesystem::path& rootDirectory = {}
        );

        // Waits for in-flight GPU work and releases all hardware asset pools prior to ID3D12Device teardown
        static void Shutdown() noexcept;

        [[nodiscard]] static bool IsInitialised() noexcept;
        [[nodiscard]] static AssetOperatingMode GetOperatingMode() noexcept;
        [[nodiscard]] static ID3D12Device* GetDevice() noexcept;

        // Batched GPU upload, live hot-reload polling, and deferred fence retirement controls
        static void BeginUploadBatch();
        static void EndUploadBatch(bool waitForCompletion = false);
        static size_t CollectGarbage() noexcept;
        static size_t PollHotReloads();
        [[nodiscard]] static uint64_t GetShaderGeneration() noexcept;
        static void WaitForGpuIdle();

        // Workspace directory discovery (Editor mode)
        static void RefreshWorkspaceIndex();
        [[nodiscard]] static std::span<const AssetDirectoryEntry> GetDirectoryEntries() noexcept;
        [[nodiscard]] static const AssetDirectoryEntry* FindDirectoryEntry(AssetId id) noexcept;
        [[nodiscard]] static const AssetDirectoryEntry* FindDirectoryEntry(std::string_view path) noexcept;

        // Zero-copy raw binary view access (for .ttf fonts, .trn terrain data, and raw tables)
        [[nodiscard]] static std::optional<BinaryAsset> OpenBinary(std::string_view path);
        [[nodiscard]] static std::optional<BinaryAsset> OpenBinary(AssetId id);

        // Compile-time typed asset loading and caching
        template<AssetType T>
        [[nodiscard]] static AssetHandle<T> Load(std::string_view path)
        {
            const std::string canonical = CanonicaliseAssetPath(path);
            const AssetId id            = AssetId::FromPath(canonical);
            return LoadInternal<T>(id, canonical);
        }

        template<AssetType T>
        [[nodiscard]] static AssetHandle<T> LoadById(AssetId id)
        {
            return LoadInternal<T>(id, {});
        }

        // Loads or retrieves a compiled shader stage keyed by path, entry point, and shader stage
        [[nodiscard]] static AssetHandle<Renderer::Shader> LoadShader(
            std::string_view shaderPath,
            std::string_view entryPoint,
            Renderer::ShaderStage stage
        );

        // Registers an in-memory or procedural asset (e.g. "primitive/cube.mesh") directly into the pool
        template<typename T>
            requires std::movable<T>
        static AssetHandle<T> Register(std::string_view logicalPath, T&& instance, bool isProcedural = true)
        {
            const std::string canonical = CanonicaliseAssetPath(logicalPath);
            const AssetId id            = AssetId::FromPath(canonical);
            RegisterDirectoryMetadata(id, canonical, {}, ClassifyAssetExtension(canonical), 0ull, isProcedural);

            auto& pool = GetPool<T>();
            if (const AssetHandle<T> existing = pool.FindHandle(id); existing.IsValid())
            {
                if (auto displaced = pool.ReplaceInPlace(existing, std::forward<T>(instance)))
                {
                    RetireDisplacedAsset(std::move(*displaced));
                }
                return existing;
            }
            return pool.Insert(id, std::forward<T>(instance), canonical);
        }

        // Creates a material in-memory and optionally persists it as a human-readable .mat file in Editor mode
        static AssetHandle<Renderer::Material> CreateMaterial(
            std::string_view logicalPath,
            Renderer::Material&& material,
            bool saveToDisk = true
        );

        // Persists an existing loaded material back to its loose .mat file on disc (Editor mode)
        static bool SaveMaterial(AssetHandle<Renderer::Material> handle);

        // Reloads an already-resident asset in-place from disc or archive while preserving its AssetHandle<T>
        static bool Reload(AssetId id);
        static bool Reload(std::string_view path);

        // Re-loads all resident shader stages via ShaderCache (loading cached .cso files or recompiling if stale)
        static size_t RefreshShadersFromCache();

        // O(1) non-owning pointer retrieval from the typed pool
        template<typename T>
        [[nodiscard]] static T* TryGet(AssetHandle<T> handle) noexcept
        {
            return GetPool<T>().TryGet(handle);
        }

        template<typename T>
        [[nodiscard]] static AssetHandle<T> FindLoaded(AssetId id) noexcept
        {
            return GetPool<T>().FindHandle(id);
        }

        template<typename T>
        [[nodiscard]] static AssetHandle<T> FindLoaded(std::string_view path) noexcept
        {
            return GetPool<T>().FindByPath(path);
        }

        template<typename T>
        [[nodiscard]] static std::string_view GetPath(AssetHandle<T> handle) noexcept
        {
            return GetPool<T>().GetPath(handle);
        }

        template<typename T>
        [[nodiscard]] static AssetId GetId(AssetHandle<T> handle) noexcept
        {
            return GetPool<T>().GetId(handle);
        }

        template<typename T, typename Fn>
        static void ForEachLoaded(Fn&& visitor)
        {
            GetPool<T>().ForEachLoaded(std::forward<Fn>(visitor));
        }

    private:
        template<typename T>
        [[nodiscard]] static AssetPool<T>& GetPool() noexcept;

        template<AssetType T>
        [[nodiscard]] static AssetHandle<T> LoadInternal(AssetId id, std::string_view canonicalHint);

        static void RegisterDirectoryMetadata(
            AssetId id,
            std::string canonicalPath,
            std::filesystem::path diskPath,
            ArchiveCategory category,
            uint64_t byteSize,
            bool isProcedural
        );

        static void ResolveMaterialTextures(Renderer::Material& material);
        static void RetireDisplacedAsset(Renderer::Mesh&& mesh);
        static void RetireDisplacedAsset(Renderer::Texture&& texture);
        static void RetireDisplacedAsset(Renderer::Material&& material) noexcept;
        static void RetireDisplacedAsset(Renderer::Shader&& shader) noexcept;
    };
}
