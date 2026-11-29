// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Assets.h"
#include "AssetWatcher.h"
#include "Core/Logger.h"
#include "Renderer/ShaderCache.h"

#include <algorithm>
#include <format>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Sandbox3D::Engine
{
    namespace
    {
        struct ShaderReloadDescriptor
        {
            std::filesystem::path diskPath;
            std::string           entryPoint;
            Renderer::ShaderStage stage{ Renderer::ShaderStage::Vertex };
        };

        struct AssetsState
        {
            bool                                             initialised{ false };
            AssetOperatingMode                               mode{ AssetOperatingMode::Editor };
            ID3D12Device*                                    device{ nullptr };
            ID3D12CommandQueue*                              commandQueue{ nullptr };
            std::filesystem::path                            workspaceRoot;
            std::filesystem::path                            archivesRoot;

            AssetUploadContext                               uploadContext;
            ArchiveMountTable                                mountTable;
            AssetWatcher                                     watcher;
            uint64_t                                         shaderGeneration{ 1 };
            std::unordered_map<std::string, uint64_t>        suppressedSaveTimestamps;

            std::vector<AssetDirectoryEntry>                 directoryEntries;
            std::unordered_map<AssetId, size_t>              directoryIndexById;
            std::unordered_map<AssetId, ShaderReloadDescriptor> shaderDescriptors;

            AssetPool<Renderer::Mesh>                        meshPool;
            AssetPool<Renderer::Texture>                     texturePool;
            AssetPool<Renderer::Material>                    materialPool;
            AssetPool<Renderer::Shader>                      shaderPool;
        };

        [[nodiscard]] uint64_t ReadLastWriteTicks(const std::filesystem::path& path) noexcept
        {
            std::error_code ec;
            const auto wt = std::filesystem::last_write_time(path, ec);
            return ec ? 0ull : static_cast<uint64_t>(wt.time_since_epoch().count());
        }

        [[nodiscard]] std::string NormaliseDiskKey(const std::filesystem::path& path)
        {
            std::error_code ec;
            const std::filesystem::path canonical = std::filesystem::weakly_canonical(path, ec);
            return CanonicaliseAssetPath((ec ? path : canonical).generic_string());
        }

        [[nodiscard]] AssetsState& State() noexcept
        {
            static AssetsState s_state;
            return s_state;
        }
    }

    template<>
    AssetPool<Renderer::Mesh>& Assets::GetPool<Renderer::Mesh>() noexcept
    {
        return State().meshPool;
    }

    template<>
    AssetPool<Renderer::Texture>& Assets::GetPool<Renderer::Texture>() noexcept
    {
        return State().texturePool;
    }

    template<>
    AssetPool<Renderer::Material>& Assets::GetPool<Renderer::Material>() noexcept
    {
        return State().materialPool;
    }

    template<>
    AssetPool<Renderer::Shader>& Assets::GetPool<Renderer::Shader>() noexcept
    {
        return State().shaderPool;
    }

    AssetOperatingMode Assets::DetectDefaultOperatingMode(const std::filesystem::path& rootDirectory) noexcept
    {
        std::error_code ec;
        const std::filesystem::path base = rootDirectory.empty() ? std::filesystem::current_path(ec) : rootDirectory;
        if (ec)
        {
            return AssetOperatingMode::Editor;
        }

        if (std::filesystem::exists(base / "resources", ec) && std::filesystem::is_directory(base / "resources", ec))
        {
            return AssetOperatingMode::Editor;
        }

        if (std::filesystem::exists(base / "archives" / "Shaders.3da", ec) ||
            std::filesystem::exists(base / "Shaders.3da", ec))
        {
            return AssetOperatingMode::Exported;
        }

        return AssetOperatingMode::Editor;
    }

    void Assets::Initialise(
        ID3D12Device* device,
        ID3D12CommandQueue* commandQueue,
        AssetOperatingMode mode,
        const std::filesystem::path& rootDirectory
    )
    {
        Shutdown();

        AssetsState& state = State();
        state.device       = device;
        state.commandQueue = commandQueue;
        state.mode         = mode;

        if (device && commandQueue)
        {
            state.uploadContext.Initialise(device, commandQueue);
        }

        if (mode == AssetOperatingMode::Editor)
        {
            state.workspaceRoot = rootDirectory.empty() ? std::filesystem::current_path() : rootDirectory;
            Renderer::ShaderCache::Get().SetCookedMode(false);
            state.initialised = true;
            RefreshWorkspaceIndex();
            (void)state.watcher.WatchDirectory(state.workspaceRoot / "resources", "");
            (void)state.watcher.WatchDirectory(state.workspaceRoot / "source" / "Shaders", "shaders");
        }
        else
        {
            state.archivesRoot = rootDirectory.empty() ? (std::filesystem::current_path() / "archives") : rootDirectory;
            Renderer::ShaderCache::Get().SetCookedMode(true);
            const size_t mounted = state.mountTable.MountDirectory(state.archivesRoot);
            state.initialised    = true;
            Core::Logger::LogInfo(std::format(
                "[Assets] Exported mode initialised ({} .3da archive(s) mounted, {} asset(s) indexed).",
                mounted,
                state.mountTable.IndexedAssetCount()
            ));
        }
    }

    void Assets::Shutdown() noexcept
    {
        AssetsState& state = State();
        if (!state.initialised && !state.uploadContext.IsInitialised())
        {
            return;
        }

        state.watcher.Stop();
        state.suppressedSaveTimestamps.clear();
        state.uploadContext.WaitForIdle();

        state.materialPool.Clear();
        state.meshPool.Clear();
        state.texturePool.Clear();
        state.shaderPool.Clear();

        state.mountTable.UnmountAll();
        state.directoryEntries.clear();
        state.directoryIndexById.clear();
        state.shaderDescriptors.clear();

        state.uploadContext.Shutdown();
        state.device       = nullptr;
        state.commandQueue = nullptr;
        state.initialised  = false;
    }

    bool Assets::IsInitialised() noexcept
    {
        return State().initialised;
    }

    AssetOperatingMode Assets::GetOperatingMode() noexcept
    {
        return State().mode;
    }

    ID3D12Device* Assets::GetDevice() noexcept
    {
        return State().device;
    }

    void Assets::BeginUploadBatch()
    {
        State().uploadContext.BeginBatch();
    }

    void Assets::EndUploadBatch(bool waitForCompletion)
    {
        State().uploadContext.EndBatch(waitForCompletion);
    }

    size_t Assets::CollectGarbage() noexcept
    {
        return State().uploadContext.CollectGarbage();
    }

    uint64_t Assets::GetShaderGeneration() noexcept
    {
        return State().shaderGeneration;
    }

    size_t Assets::PollHotReloads()
    {
        AssetsState& state = State();
        if (!state.initialised || state.mode != AssetOperatingMode::Editor || !state.watcher.IsWatching())
        {
            return 0;
        }

        const std::vector<WatchedFileEvent> events = state.watcher.PollChanges();
        if (events.empty())
        {
            return 0;
        }

        bool needsIndexRefresh = false;
        std::unordered_set<AssetId> assetsToReload;
        std::vector<std::string> modifiedShaderKeys;

        for (const auto& ev : events)
        {
            if (ev.action == WatchedFileAction::Added ||
                ev.action == WatchedFileAction::Removed ||
                ev.action == WatchedFileAction::Renamed)
            {
                needsIndexRefresh = true;
            }

            if (ev.action == WatchedFileAction::Removed)
            {
                continue;
            }

            std::error_code ec;
            if (!std::filesystem::exists(ev.diskPath, ec) || !std::filesystem::is_regular_file(ev.diskPath, ec))
            {
                continue;
            }

            const std::string diskKey = NormaliseDiskKey(ev.diskPath);
            if (const auto supIt = state.suppressedSaveTimestamps.find(diskKey);
                supIt != state.suppressedSaveTimestamps.end())
            {
                const uint64_t suppressedTicks = supIt->second;
                const uint64_t currentTicks    = ReadLastWriteTicks(ev.diskPath);
                state.suppressedSaveTimestamps.erase(supIt);
                if (currentTicks != 0ull && currentTicks == suppressedTicks)
                {
                    continue;
                }
            }

            const std::string combinedLogical = ev.logicalPrefix.empty()
                ? ev.relativePath.generic_string()
                : std::format("{}/{}", ev.logicalPrefix, ev.relativePath.generic_string());

            const ArchiveCategory category = ClassifyAssetExtension(combinedLogical);
            if (category == ArchiveCategory::Unknown)
            {
                continue;
            }

            if (category == ArchiveCategory::Shaders)
            {
                modifiedShaderKeys.push_back(diskKey);
            }
            else
            {
                assetsToReload.insert(AssetId::FromPath(combinedLogical));
            }
        }

        if (needsIndexRefresh)
        {
            RefreshWorkspaceIndex();
        }
        else
        {
            // Refresh cached file sizes on modified directory entries
            for (const AssetId id : assetsToReload)
            {
                if (const auto it = state.directoryIndexById.find(id); it != state.directoryIndexById.end())
                {
                    std::error_code ec;
                    AssetDirectoryEntry& dirEntry = state.directoryEntries[it->second];
                    if (!dirEntry.diskPath.empty() && std::filesystem::exists(dirEntry.diskPath, ec))
                    {
                        dirEntry.byteSize = static_cast<uint64_t>(std::filesystem::file_size(dirEntry.diskPath, ec));
                    }
                }
            }
        }

        size_t reloadedCount = 0;

        for (const AssetId id : assetsToReload)
        {
            if (Reload(id))
            {
                ++reloadedCount;
            }
        }

        if (!modifiedShaderKeys.empty())
        {
            std::vector<AssetId> affectedShaderIds;
            for (const auto& [shaderId, desc] : state.shaderDescriptors)
            {
                const auto deps = Renderer::ShaderCache::Get().ResolveDependencies(desc.diskPath);
                bool matched = false;
                for (const auto& dep : deps)
                {
                    const std::string depKey = NormaliseDiskKey(dep);
                    if (std::find(modifiedShaderKeys.begin(), modifiedShaderKeys.end(), depKey) != modifiedShaderKeys.end())
                    {
                        matched = true;
                        break;
                    }
                }

                if (matched)
                {
                    affectedShaderIds.push_back(shaderId);
                }
            }

            bool anyShaderReloaded = false;
            for (const AssetId shaderId : affectedShaderIds)
            {
                if (Reload(shaderId))
                {
                    anyShaderReloaded = true;
                    ++reloadedCount;
                }
            }

            if (anyShaderReloaded)
            {
                ++state.shaderGeneration;
            }
        }

        return reloadedCount;
    }

    void Assets::WaitForGpuIdle()
    {
        State().uploadContext.WaitForIdle();
    }

    void Assets::RegisterDirectoryMetadata(
        AssetId id,
        std::string canonicalPath,
        std::filesystem::path diskPath,
        ArchiveCategory category,
        uint64_t byteSize,
        bool isProcedural
    )
    {
        if (!id.IsValid())
        {
            return;
        }

        AssetsState& state = State();
        if (const auto it = state.directoryIndexById.find(id); it != state.directoryIndexById.end())
        {
            AssetDirectoryEntry& entry = state.directoryEntries[it->second];
            entry.canonicalPath = std::move(canonicalPath);
            entry.diskPath      = std::move(diskPath);
            entry.category      = category;
            entry.byteSize      = byteSize;
            entry.isProcedural  = isProcedural;
            return;
        }

        const size_t newIndex = state.directoryEntries.size();
        state.directoryEntries.push_back(AssetDirectoryEntry{
            .id            = id,
            .canonicalPath = std::move(canonicalPath),
            .diskPath      = std::move(diskPath),
            .category      = category,
            .byteSize      = byteSize,
            .isProcedural  = isProcedural
        });
        state.directoryIndexById[id] = newIndex;
    }

    void Assets::RefreshWorkspaceIndex()
    {
        AssetsState& state = State();
        if (state.mode != AssetOperatingMode::Editor)
        {
            return;
        }

        // Preserve procedural entries across workspace re-scans
        std::vector<AssetDirectoryEntry> preservedProcedural;
        for (const auto& entry : state.directoryEntries)
        {
            if (entry.isProcedural)
            {
                preservedProcedural.push_back(entry);
            }
        }

        state.directoryEntries.clear();
        state.directoryIndexById.clear();

        for (auto& proc : preservedProcedural)
        {
            const AssetId procId = proc.id;
            RegisterDirectoryMetadata(
                procId,
                 std::move(proc.canonicalPath),
                std::move(proc.diskPath),
                proc.category,
                proc.byteSize,
                true
            );
        }

        const auto scanMountFolder = [&](const std::filesystem::path& folderPath, std::string_view logicalPrefix)
        {
            std::error_code ec;
            if (!std::filesystem::exists(folderPath, ec) || !std::filesystem::is_directory(folderPath, ec))
            {
                return;
            }

            for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(folderPath, ec))
            {
                if (!dirEntry.is_regular_file(ec))
                {
                    continue;
                }

                const std::filesystem::path relPath = std::filesystem::relative(dirEntry.path(), folderPath, ec);
                if (ec)
                {
                    continue;
                }

                const std::string combinedLogical = logicalPrefix.empty()
                    ? relPath.generic_string()
                    : std::format("{}/{}", logicalPrefix, relPath.generic_string());

                const ArchiveCategory category = ClassifyAssetExtension(combinedLogical);
                if (category == ArchiveCategory::Unknown)
                {
                    continue;
                }

                const std::string canonical = CanonicaliseAssetPath(combinedLogical);
                const AssetId id            = AssetId::FromPath(canonical);
                const uint64_t byteSize     = static_cast<uint64_t>(dirEntry.file_size(ec));

                RegisterDirectoryMetadata(id, canonical, dirEntry.path(), category, byteSize, false);
            }
        };

        const std::filesystem::path baseRoot = state.workspaceRoot.empty()
            ? std::filesystem::current_path()
            : state.workspaceRoot;

        scanMountFolder(baseRoot / "resources", "");
        scanMountFolder(baseRoot / "source" / "Shaders", "shaders");

        // Sort entries alphabetically by canonicalPath for clean, deterministic Editor display
        std::sort(state.directoryEntries.begin(), state.directoryEntries.end(),
            [](const AssetDirectoryEntry& lhs, const AssetDirectoryEntry& rhs)
            {
                return lhs.canonicalPath < rhs.canonicalPath;
            });

        state.directoryIndexById.clear();
        for (size_t i = 0; i < state.directoryEntries.size(); ++i)
        {
            state.directoryIndexById[state.directoryEntries[i].id] = i;
        }
    }

    std::span<const AssetDirectoryEntry> Assets::GetDirectoryEntries() noexcept
    {
        return State().directoryEntries;
    }

    const AssetDirectoryEntry* Assets::FindDirectoryEntry(AssetId id) noexcept
    {
        if (!id.IsValid())
        {
            return nullptr;
        }
        const AssetsState& state = State();
        const auto it            = state.directoryIndexById.find(id);
        return (it != state.directoryIndexById.end()) ? &state.directoryEntries[it->second] : nullptr;
    }

    const AssetDirectoryEntry* Assets::FindDirectoryEntry(std::string_view path) noexcept
    {
        return FindDirectoryEntry(AssetId::FromPath(path));
    }

    std::optional<BinaryAsset> Assets::OpenBinary(std::string_view path)
    {
        const std::string canonical = CanonicaliseAssetPath(path);
        const AssetId id            = AssetId::FromPath(canonical);
        if (!id.IsValid())
        {
            return std::nullopt;
        }

        AssetsState& state = State();
        if (state.mode == AssetOperatingMode::Exported)
        {
            if (const auto slice = state.mountTable.Find(id); slice.has_value())
            {
                return BinaryAsset::FromArchiveSlice(*slice);
            }
            return std::nullopt;
        }

        std::filesystem::path diskPath;
        if (const AssetDirectoryEntry* entry = FindDirectoryEntry(id); entry && !entry->diskPath.empty())
        {
            diskPath = entry->diskPath;
        }
        else
        {
            const std::filesystem::path baseRoot = state.workspaceRoot.empty()
                ? std::filesystem::current_path()
                : state.workspaceRoot;

            constexpr std::string_view shadersPrefix = "shaders/";
            if (canonical.starts_with(shadersPrefix))
            {
                diskPath = baseRoot / "source" / "Shaders" / canonical.substr(shadersPrefix.size());
            }
            else
            {
                diskPath = baseRoot / "resources" / canonical;
            }
        }

        MappedFile mapped;
        if (!mapped.Open(diskPath))
        {
            return std::nullopt;
        }
        return BinaryAsset::FromMappedFile(std::move(mapped));
    }

    std::optional<BinaryAsset> Assets::OpenBinary(AssetId id)
    {
        if (!id.IsValid())
        {
            return std::nullopt;
        }

        AssetsState& state = State();
        if (state.mode == AssetOperatingMode::Exported)
        {
            if (const auto slice = state.mountTable.Find(id); slice.has_value())
            {
                return BinaryAsset::FromArchiveSlice(*slice);
            }
            return std::nullopt;
        }

        if (const AssetDirectoryEntry* entry = FindDirectoryEntry(id); entry && !entry->diskPath.empty())
        {
            MappedFile mapped;
            if (mapped.Open(entry->diskPath))
            {
                return BinaryAsset::FromMappedFile(std::move(mapped));
            }
        }
        return std::nullopt;
    }

    template<AssetType T>
    AssetHandle<T> Assets::LoadInternal(AssetId id, std::string_view canonicalHint)
    {
        if (!id.IsValid())
        {
            return AssetHandle<T>::Invalid();
        }

        auto& pool = GetPool<T>();
        if (const AssetHandle<T> cached = pool.FindHandle(id); cached.IsValid())
        {
            return cached;
        }

        std::string resolvedCanonical(canonicalHint);
        std::filesystem::path diskPath;
        if (const AssetDirectoryEntry* dirEntry = FindDirectoryEntry(id))
        {
            if (resolvedCanonical.empty())
            {
                resolvedCanonical = dirEntry->canonicalPath;
            }
            diskPath = dirEntry->diskPath;
        }

        std::optional<BinaryAsset> binary = !resolvedCanonical.empty()
            ? OpenBinary(resolvedCanonical)
            : OpenBinary(id);

        if (!binary.has_value())
        {
            return AssetHandle<T>::Invalid();
        }

        AssetsState& state = State();
        const AssetLoadContext loadCtx{
            .device        = state.device,
            .uploadContext = &state.uploadContext,
            .mode          = state.mode,
            .diskPath      = diskPath
        };

        std::optional<T> loaded = AssetLoader<T>::Load(loadCtx, binary->Bytes(), resolvedCanonical);
        if (!loaded.has_value())
        {
            return AssetHandle<T>::Invalid();
        }

        if constexpr (std::same_as<T, Renderer::Material>)
        {
            ResolveMaterialTextures(*loaded);
        }

        return pool.Insert(id, std::move(*loaded), std::move(resolvedCanonical));
    }

    template AssetHandle<Renderer::Mesh> Assets::LoadInternal<Renderer::Mesh>(AssetId, std::string_view);
    template AssetHandle<Renderer::Texture> Assets::LoadInternal<Renderer::Texture>(AssetId, std::string_view);
    template AssetHandle<Renderer::Material> Assets::LoadInternal<Renderer::Material>(AssetId, std::string_view);
    template AssetHandle<Renderer::Shader> Assets::LoadInternal<Renderer::Shader>(AssetId, std::string_view);

    AssetHandle<Renderer::Shader> Assets::LoadShader(
        std::string_view shaderPath,
        std::string_view entryPoint,
        Renderer::ShaderStage stage
    )
    {
        const std::string shaderKey = FormatShaderAssetKey(shaderPath, entryPoint, stage);
        const AssetId id            = AssetId::FromPath(shaderKey);
        if (!id.IsValid())
        {
            return AssetHandle<Renderer::Shader>::Invalid();
        }

        AssetsState& state = State();
        if (const AssetHandle<Renderer::Shader> cached = state.shaderPool.FindHandle(id); cached.IsValid())
        {
            return cached;
        }

        if (state.mode == AssetOperatingMode::Exported)
        {
            return LoadInternal<Renderer::Shader>(id, shaderKey);
        }

        // Resolve loose HLSL path in Editor mode, preserving original on-disk casing for ShaderCache filenames
        std::filesystem::path hlslDiskPath;
        if (const AssetDirectoryEntry* dirEntry = FindDirectoryEntry(AssetId::FromPath(shaderPath));
            dirEntry && !dirEntry->diskPath.empty())
        {
            hlslDiskPath = dirEntry->diskPath;
        }
        else
        {
            std::error_code ec;
            const std::filesystem::path directPath(shaderPath);
            if (std::filesystem::exists(directPath, ec))
            {
                hlslDiskPath = directPath;
            }
            else
            {
                std::string normFile = CanonicaliseAssetPath(shaderPath);
                constexpr std::string_view shadersPrefix = "shaders/";
                if (normFile.starts_with(shadersPrefix))
                {
                    normFile.erase(0, shadersPrefix.size());
                }

                const std::filesystem::path baseRoot = state.workspaceRoot.empty()
                    ? std::filesystem::current_path()
                    : state.workspaceRoot;

                hlslDiskPath = baseRoot / "source" / "Shaders" / normFile;
            }
        }

        try
        {
            Renderer::Shader shader;
            shader.CompileFromFile(hlslDiskPath, std::string(entryPoint), stage);
            if (shader.GetBufferSize() == 0)
            {
                return AssetHandle<Renderer::Shader>::Invalid();
            }

            state.shaderDescriptors[id] = ShaderReloadDescriptor{
                .diskPath   = hlslDiskPath,
                .entryPoint = std::string(entryPoint),
                .stage      = stage
            };

            return state.shaderPool.Insert(id, std::move(shader), shaderKey);
        }
        catch (const std::exception& e)
        {
            Core::Logger::LogError(std::format("[Assets] Shader compilation failed for '{}': {}", shaderKey, e.what()));
            return AssetHandle<Renderer::Shader>::Invalid();
        }
    }

    AssetHandle<Renderer::Material> Assets::CreateMaterial(
        std::string_view logicalPath,
        Renderer::Material&& material,
        bool saveToDisk
    )
    {
        const std::string canonical = CanonicaliseAssetPath(logicalPath);
        const AssetId id            = AssetId::FromPath(canonical);
        ResolveMaterialTextures(material);

        AssetsState& state = State();
        std::filesystem::path diskPath;
        if (state.mode == AssetOperatingMode::Editor && !canonical.empty())
        {
            const std::filesystem::path baseRoot = state.workspaceRoot.empty()
                ? std::filesystem::current_path()
                : state.workspaceRoot;
            diskPath = baseRoot / "resources" / canonical;

            if (saveToDisk)
            {
                if (material.SaveToTextFile(diskPath))
                {
                    state.suppressedSaveTimestamps[NormaliseDiskKey(diskPath)] = ReadLastWriteTicks(diskPath);
                }
            }

            std::error_code ec;
            const uint64_t byteSize = std::filesystem::exists(diskPath, ec)
                ? static_cast<uint64_t>(std::filesystem::file_size(diskPath, ec))
                : 0ull;
            RegisterDirectoryMetadata(id, canonical, diskPath, ArchiveCategory::Materials, byteSize, false);
        }

        if (const AssetHandle<Renderer::Material> existing = state.materialPool.FindHandle(id); existing.IsValid())
        {
            if (auto displaced = state.materialPool.ReplaceInPlace(existing, std::move(material)))
            {
                RetireDisplacedAsset(std::move(*displaced));
            }
            return existing;
        }

        return state.materialPool.Insert(id, std::move(material), canonical);
    }

    bool Assets::SaveMaterial(AssetHandle<Renderer::Material> handle)
    {
        AssetsState& state = State();
        if (state.mode != AssetOperatingMode::Editor)
        {
            return false;
        }

        const Renderer::Material* material = state.materialPool.TryGet(handle);
        if (!material)
        {
            return false;
        }

        const std::string_view canonical = state.materialPool.GetPath(handle);
        if (canonical.empty())
        {
            return false;
        }

        const std::filesystem::path baseRoot = state.workspaceRoot.empty()
            ? std::filesystem::current_path()
            : state.workspaceRoot;
        const std::filesystem::path diskPath = baseRoot / "resources" / canonical;

        if (!material->SaveToTextFile(diskPath))
        {
            return false;
        }

        state.suppressedSaveTimestamps[NormaliseDiskKey(diskPath)] = ReadLastWriteTicks(diskPath);

        std::error_code ec;
        const uint64_t byteSize = static_cast<uint64_t>(std::filesystem::file_size(diskPath, ec));
        RegisterDirectoryMetadata(state.materialPool.GetId(handle), std::string(canonical), diskPath, ArchiveCategory::Materials, byteSize, false);
        return true;
    }

    bool Assets::Reload(AssetId id)
    {
        if (!id.IsValid())
        {
            return false;
        }

        AssetsState& state = State();
        const AssetLoadContext loadCtx{
            .device        = state.device,
            .uploadContext = &state.uploadContext,
            .mode          = state.mode,
            .diskPath      = {}
        };

        if (const auto handle = state.meshPool.FindHandle(id); handle.IsValid())
        {
            const std::string canonical(state.meshPool.GetPath(handle));
            auto binary = !canonical.empty() ? OpenBinary(canonical) : OpenBinary(id);
            if (!binary.has_value())
            {
                return false;
            }
            auto updated = AssetLoader<Renderer::Mesh>::Load(loadCtx, binary->Bytes(), canonical);
            if (!updated.has_value())
            {
                return false;
            }
            if (auto displaced = state.meshPool.ReplaceInPlace(handle, std::move(*updated)))
            {
                RetireDisplacedAsset(std::move(*displaced));
            }
            return true;
        }

        if (const auto handle = state.texturePool.FindHandle(id); handle.IsValid())
        {
            const std::string canonical(state.texturePool.GetPath(handle));
            auto binary = !canonical.empty() ? OpenBinary(canonical) : OpenBinary(id);
            if (!binary.has_value())
            {
                return false;
            }
            auto updated = AssetLoader<Renderer::Texture>::Load(loadCtx, binary->Bytes(), canonical);
            if (!updated.has_value())
            {
                return false;
            }
            if (auto displaced = state.texturePool.ReplaceInPlace(handle, std::move(*updated)))
            {
                RetireDisplacedAsset(std::move(*displaced));
            }
            return true;
        }

        if (const auto handle = state.materialPool.FindHandle(id); handle.IsValid())
        {
            const std::string canonical(state.materialPool.GetPath(handle));
            auto binary = !canonical.empty() ? OpenBinary(canonical) : OpenBinary(id);
            if (!binary.has_value())
            {
                return false;
            }
            auto updated = AssetLoader<Renderer::Material>::Load(loadCtx, binary->Bytes(), canonical);
            if (!updated.has_value())
            {
                return false;
            }
            ResolveMaterialTextures(*updated);
            if (auto displaced = state.materialPool.ReplaceInPlace(handle, std::move(*updated)))
            {
                RetireDisplacedAsset(std::move(*displaced));
            }
            return true;
        }

        if (const auto handle = state.shaderPool.FindHandle(id); handle.IsValid())
        {
            if (state.mode == AssetOperatingMode::Editor)
            {
                const auto descIt = state.shaderDescriptors.find(id);
                if (descIt == state.shaderDescriptors.end())
                {
                    return false;
                }
                (void)Renderer::ShaderCache::Get().InvalidateCache(
                    descIt->second.diskPath,
                    descIt->second.entryPoint,
                    descIt->second.stage
                );
                try
                {
                    Renderer::Shader updated;
                    updated.CompileFromFile(descIt->second.diskPath, descIt->second.entryPoint, descIt->second.stage);
                    if (updated.GetBufferSize() == 0)
                    {
                        return false;
                    }
                    (void)state.shaderPool.ReplaceInPlace(handle, std::move(updated));
                    ++state.shaderGeneration;
                    return true;
                }
                catch (...)
                {
                    return false;
                }
            }

            const auto binary = OpenBinary(id);
            if (!binary.has_value())
            {
                return false;
            }
            auto updated = AssetLoader<Renderer::Shader>::Load(loadCtx, binary->Bytes(), state.shaderPool.GetPath(handle));
            if (!updated.has_value())
            {
                return false;
            }
            (void)state.shaderPool.ReplaceInPlace(handle, std::move(*updated));
            return true;
        }

        return false;
    }

    bool Assets::Reload(std::string_view path)
    {
        return Reload(AssetId::FromPath(path));
    }

    size_t Assets::RefreshShadersFromCache()
    {
        AssetsState& state = State();
        if (!state.initialised || state.mode != AssetOperatingMode::Editor)
        {
            return 0;
        }

        size_t refreshedCount = 0;
        bool anyBytecodeChanged = false;

        for (const auto& [shaderId, desc] : state.shaderDescriptors)
        {
            const auto handle = state.shaderPool.FindHandle(shaderId);
            if (!handle.IsValid())
            {
                continue;
            }

            try
            {
                Renderer::Shader updated;
                updated.CompileFromFile(desc.diskPath, desc.entryPoint, desc.stage);
                if (updated.GetBufferSize() == 0)
                {
                    continue;
                }

                const Renderer::Shader* existing = state.shaderPool.TryGet(handle);
                const bool changed = !existing ||
                    existing->GetBufferSize() != updated.GetBufferSize() ||
                    std::memcmp(existing->GetBufferPointer(), updated.GetBufferPointer(), updated.GetBufferSize()) != 0;

                if (changed)
                {
                    (void)state.shaderPool.ReplaceInPlace(handle, std::move(updated));
                    anyBytecodeChanged = true;
                }
                ++refreshedCount;
            }
            catch (const std::exception& e)
            {
                Core::Logger::LogError(std::format("[Assets] Failed to refresh shader '{}': {}", desc.diskPath.filename().string(), e.what()));
            }
        }

        if (anyBytecodeChanged)
        {
            ++state.shaderGeneration;
        }

        return refreshedCount;
    }

    void Assets::ResolveMaterialTextures(Renderer::Material& material)
    {
        AssetsState& state = State();
        if (!state.device || !state.uploadContext.IsInitialised())
        {
            return;
        }

        if (material.GetAlbedoTextureId().IsValid())
        {
            const auto handle = !material.GetAlbedoTexturePath().empty()
                ? Load<Renderer::Texture>(material.GetAlbedoTexturePath())
                : LoadById<Renderer::Texture>(material.GetAlbedoTextureId());
            material.SetAlbedoTexture(handle);
        }

        if (material.GetNormalTextureId().IsValid())
        {
            const auto handle = !material.GetNormalTexturePath().empty()
                ? Load<Renderer::Texture>(material.GetNormalTexturePath())
                : LoadById<Renderer::Texture>(material.GetNormalTextureId());
            material.SetNormalTexture(handle);
        }

        if (material.GetRoughnessTextureId().IsValid())
        {
            const auto handle = !material.GetRoughnessTexturePath().empty()
                ? Load<Renderer::Texture>(material.GetRoughnessTexturePath())
                : LoadById<Renderer::Texture>(material.GetRoughnessTextureId());
            material.SetRoughnessTexture(handle);
        }
    }

    void Assets::RetireDisplacedAsset(Renderer::Mesh&& mesh)
    {
        AssetsState& state = State();
        if (ID3D12Resource* vb = mesh.GetVertexBuffer().GetResource())
        {
            (void)state.uploadContext.RetireResource(vb);
        }
        if (ID3D12Resource* ib = mesh.GetIndexBuffer().GetResource())
        {
            (void)state.uploadContext.RetireResource(ib);
        }
    }

    void Assets::RetireDisplacedAsset(Renderer::Texture&& texture)
    {
        if (ID3D12Resource* res = texture.GetResource())
        {
            (void)State().uploadContext.RetireResource(res);
        }
    }

    void Assets::RetireDisplacedAsset([[maybe_unused]] Renderer::Material&& material) noexcept
    {
    }

    void Assets::RetireDisplacedAsset([[maybe_unused]] Renderer::Shader&& shader) noexcept
    {
    }
}
