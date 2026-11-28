// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/AssetArchive.h"
#include "Engine/AssetId.h"
#include "Engine/AssetLoaders.h"
#include "Engine/MappedFile.h"
#include "Renderer/Material.h"
#include "Renderer/Shader.h"
#include "Renderer/ShaderCache.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace Sandbox3D;
using namespace Sandbox3D::Engine;

namespace
{
    struct PackOptions
    {
        std::filesystem::path workspaceRoot{ std::filesystem::current_path() };
        std::filesystem::path outputDir{ std::filesystem::current_path() / "archives" };
        uint64_t              maxShardBytes{ DefaultMaxArchiveShardBytes };
    };

    struct DiscoveredShaderEntry
    {
        std::string           entryPoint;
        Renderer::ShaderStage stage{ Renderer::ShaderStage::Vertex };
    };

    [[nodiscard]] bool ParseArguments(int argc, char* argv[], PackOptions& outOptions)
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::string_view arg(argv[i]);
            if ((arg == "--workspace" || arg == "-w") && i + 1 < argc)
            {
                outOptions.workspaceRoot = argv[++i];
            }
            else if ((arg == "--output" || arg == "-o") && i + 1 < argc)
            {
                outOptions.outputDir = argv[++i];
            }
            else if (arg == "--max-shard-mb" && i + 1 < argc)
            {
                const unsigned long long mb = std::strtoull(argv[++i], nullptr, 10);
                if (mb > 0ull)
                {
                    constexpr uint64_t bytesPerMiB = 1024ull * 1024ull;
                    outOptions.maxShardBytes = mb * bytesPerMiB;
                }
            }
            else if (arg == "--help" || arg == "-h")
            {
                std::cout << "Usage: PackAssets [--workspace <dir>] [--output <archivesDir>] [--max-shard-mb <MiB>]\n";
                return false;
            }
        }
        return true;
    }

    // Discovers Vertex (VSMain / *VS) and Pixel (PSMain / *PS) entry point functions inside an HLSL source file
    [[nodiscard]] std::vector<DiscoveredShaderEntry> DiscoverHlslEntryPoints(const std::filesystem::path& hlslPath)
    {
        std::vector<DiscoveredShaderEntry> entries;
        std::ifstream file(hlslPath);
        if (!file.is_open())
        {
            return entries;
        }

        std::stringstream buffer;
        buffer << file.rdbuf();
        const std::string source = buffer.str();

        // Match top-level HLSL function definitions named VSMain, PSMain, *VS, or *PS
        const std::regex fnRegex(R"(\b(VSMain|PSMain|[A-Za-z_][A-Za-z0-9_]*(?:VS|PS))\s*\([^;{}]*\)\s*(?::\s*[A-Za-z0-9_]+\s*)?\{)");
        auto begin = std::sregex_iterator(source.begin(), source.end(), fnRegex);
        auto end   = std::sregex_iterator();

        for (auto it = begin; it != end; ++it)
        {
            const std::string fnName = (*it)[1].str();
            const bool isPixelStage  = fnName.ends_with("PSMain") || fnName.ends_with("PS");
            const bool isVertexStage = fnName.ends_with("VSMain") || fnName.ends_with("VS");
            if (!isPixelStage && !isVertexStage)
            {
                continue;
            }

            const Renderer::ShaderStage stage = isPixelStage
                ? Renderer::ShaderStage::Pixel
                : Renderer::ShaderStage::Vertex;

            const bool duplicate = std::any_of(entries.begin(), entries.end(), [&](const DiscoveredShaderEntry& existing)
            {
                return existing.entryPoint == fnName && existing.stage == stage;
            });
            if (!duplicate)
            {
                entries.push_back(DiscoveredShaderEntry{
                    .entryPoint = fnName,
                    .stage      = stage
                });
            }
        }

        return entries;
    }
}

int main(int argc, char* argv[])
{
    PackOptions options{};
    if (!ParseArguments(argc, argv, options))
    {
        return 0;
    }

    std::error_code ec;
    const std::filesystem::path resourcesDir = options.workspaceRoot / "resources";
    const std::filesystem::path shadersDir   = options.workspaceRoot / "source" / "Shaders";

    std::filesystem::create_directories(options.outputDir, ec);
    if (ec)
    {
        std::cerr << std::format("[PackAssets] Failed to create output directory '{}'.\n", options.outputDir.string());
        return 1;
    }

    constexpr size_t categoryCount = static_cast<size_t>(ArchiveCategory::Count);
    std::array<ArchiveWriter, categoryCount> writers{};

    Renderer::ShaderCache& shaderCache = Renderer::ShaderCache::Get();
    shaderCache.SetCookedMode(false);
    shaderCache.SetCacheDirectory(options.workspaceRoot / "intermediate" / "cache" / "shaders");

    size_t packedShaders   = 0;
    size_t packedMaterials = 0;
    size_t packedBinary    = 0;

    // Cook HLSL shader stages from source/Shaders into Shaders.3da
    if (std::filesystem::exists(shadersDir, ec) && std::filesystem::is_directory(shadersDir, ec))
    {
        std::vector<std::filesystem::path> hlslFiles;
        for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(shadersDir, ec))
        {
            if (!dirEntry.is_regular_file(ec))
            {
                continue;
            }
            const std::string ext = CanonicaliseAssetPath(dirEntry.path().extension().string());
            if (ext == ".hlsl")
            {
                hlslFiles.push_back(dirEntry.path());
            }
        }
        std::sort(hlslFiles.begin(), hlslFiles.end());

        for (const auto& hlslPath : hlslFiles)
        {
            const std::filesystem::path relPath = std::filesystem::relative(hlslPath, shadersDir, ec);
            if (ec)
            {
                continue;
            }

            const std::string logicalShaderPath = std::format("shaders/{}", relPath.generic_string());
            const auto discovered = DiscoverHlslEntryPoints(hlslPath);
            for (const auto& stageEntry : discovered)
            {
                try
                {
                    auto blob = shaderCache.LoadOrCompile(hlslPath, stageEntry.entryPoint, stageEntry.stage);
                    if (!blob || blob->GetBufferSize() == 0)
                    {
                        std::cerr << std::format("[PackAssets] Empty bytecode for '{}' [{}].\n", logicalShaderPath, stageEntry.entryPoint);
                        return 1;
                    }

                    const std::string shaderKey = FormatShaderAssetKey(logicalShaderPath, stageEntry.entryPoint, stageEntry.stage);
                    const AssetId shaderAssetId = AssetId::FromPath(shaderKey);

                    const std::span<const std::byte> bytecodeBytes(
                        static_cast<const std::byte*>(blob->GetBufferPointer()),
                        blob->GetBufferSize()
                    );
                    writers[static_cast<size_t>(ArchiveCategory::Shaders)].AddEntry(shaderAssetId, bytecodeBytes);
                    ++packedShaders;
                }
                catch (const std::exception& ex)
                {
                    std::cerr << std::format("[PackAssets] Shader cook error in '{}' [{}]: {}\n", logicalShaderPath, stageEntry.entryPoint, ex.what());
                    return 1;
                }
            }
        }
    }

    // Cook .mat materials to binary S3MT and pack all other typed assets under resources/
    if (std::filesystem::exists(resourcesDir, ec) && std::filesystem::is_directory(resourcesDir, ec))
    {
        std::vector<std::filesystem::path> resourceFiles;
        for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(resourcesDir, ec))
        {
            if (dirEntry.is_regular_file(ec))
            {
                resourceFiles.push_back(dirEntry.path());
            }
        }
        std::sort(resourceFiles.begin(), resourceFiles.end());

        for (const auto& filePath : resourceFiles)
        {
            const std::filesystem::path relPath = std::filesystem::relative(filePath, resourcesDir, ec);
            if (ec)
            {
                continue;
            }

            const std::string canonical = CanonicaliseAssetPath(relPath.generic_string());
            const ArchiveCategory category = ClassifyAssetExtension(canonical);
            if (category == ArchiveCategory::Unknown || category == ArchiveCategory::Shaders)
            {
                continue;
            }

            const AssetId id = AssetId::FromPath(canonical);
            if (!id.IsValid())
            {
                continue;
            }

            if (category == ArchiveCategory::Materials)
            {
                auto material = Renderer::Material::LoadFromFile(filePath);
                if (!material)
                {
                    std::cerr << std::format("[PackAssets] Failed to parse material '{}'.\n", canonical);
                    return 1;
                }

                const std::vector<std::byte> binaryS3mt = material->SerialiseToBinary();
                writers[static_cast<size_t>(ArchiveCategory::Materials)].AddEntry(id, binaryS3mt);
                ++packedMaterials;
            }
            else
            {
                MappedFile mapped;
                if (!mapped.Open(filePath))
                {
                    std::cerr << std::format("[PackAssets] Failed to map resource '{}'.\n", filePath.string());
                    return 1;
                }
                writers[static_cast<size_t>(category)].AddEntry(id, mapped.Bytes());
                ++packedBinary;
            }
        }
    }

    // Emit all 10 sorted .3da archives (writing valid 64-byte 0-entry S3DA headers for unpopulated categories)
    size_t emittedArchiveFiles = 0;
    for (size_t i = 0; i < categoryCount; ++i)
    {
        const auto category = static_cast<ArchiveCategory>(i);
        const auto writtenPaths = writers[i].WriteCategoryArchives(
            options.outputDir,
            category,
            options.maxShardBytes,
            BaseArchivePriority
        );
        if (writtenPaths.empty())
        {
            std::cerr << std::format(
                "[PackAssets] Failed to write archive for category '{}'.\n",
                GetArchiveCategoryBaseName(category)
            );
            return 1;
        }
        emittedArchiveFiles += writtenPaths.size();
    }

    std::cout << std::format(
        "[PackAssets] Emitted {} .3da archive(s) into '{}' ({} shader stages, {} S3MT materials, {} binary assets).\n",
        emittedArchiveFiles,
        options.outputDir.string(),
        packedShaders,
        packedMaterials,
        packedBinary
    );
    return 0;
}
