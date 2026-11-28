// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "AssetLoaders.h"
#include "AssetId.h"
#include "Core/Logger.h"
#include "Renderer/ShaderCache.h"

#include <cstring>
#include <format>

namespace Sandbox3D::Engine
{
    std::string FormatShaderAssetKey(
        std::string_view shaderPath,
        std::string_view entryPoint,
        Renderer::ShaderStage stage
    )
    {
        std::string normPath = CanonicaliseAssetPath(shaderPath);
        constexpr std::string_view shadersPrefix = "shaders/";
        if (!normPath.starts_with(shadersPrefix))
        {
            normPath = std::string(shadersPrefix) + normPath;
        }

        std::string lowerEntry;
        lowerEntry.reserve(entryPoint.size());
        for (const char ch : entryPoint)
        {
            lowerEntry.push_back(Detail::ToLowerAscii(ch));
        }

        const std::string_view stageTag = (stage == Renderer::ShaderStage::Pixel) ? "ps" : "vs";
        return std::format("{}:{}:{}", normPath, lowerEntry, stageTag);
    }

    std::optional<Renderer::Mesh> AssetLoader<Renderer::Mesh>::Load(
        const AssetLoadContext& context,
        std::span<const std::byte> bytes,
        std::string_view canonicalPath
    )
    {
        Renderer::Mesh mesh;
        if (!mesh.InitialiseFromMemory(context.device, bytes, canonicalPath))
        {
            return std::nullopt;
        }
        return std::optional<Renderer::Mesh>(std::move(mesh));
    }

    std::optional<Renderer::Texture> AssetLoader<Renderer::Texture>::Load(
        const AssetLoadContext& context,
        std::span<const std::byte> bytes,
        std::string_view canonicalPath
    )
    {
        if (!context.device || !context.uploadContext || !context.uploadContext->IsInitialised())
        {
            return std::nullopt;
        }

        try
        {
            ID3D12GraphicsCommandList* cmdList = context.uploadContext->AcquireCommandList();
            if (!cmdList)
            {
                return std::nullopt;
            }

            ComPtr<ID3D12Resource> stagingBuffer;
            const std::string stem = std::filesystem::path(canonicalPath).stem().string();
            auto loaded = Renderer::Texture::LoadFromDdsMemory(
                context.device,
                cmdList,
                bytes,
                stagingBuffer,
                stem
            );
            if (!loaded)
            {
                return std::nullopt;
            }

            context.uploadContext->TrackStagingResource(std::move(stagingBuffer));
            (void)context.uploadContext->FlushUploads(false);
            return std::optional<Renderer::Texture>(std::move(*loaded));
        }
        catch (const std::exception& e)
        {
            Core::Logger::LogError(std::format("[Assets] Failed to load texture '{}': {}", canonicalPath, e.what()));
            return std::nullopt;
        }
    }

    std::optional<Renderer::Material> AssetLoader<Renderer::Material>::Load(
        [[maybe_unused]] const AssetLoadContext& context,
        std::span<const std::byte> bytes,
        std::string_view canonicalPath
    )
    {
        const std::string fallbackStem = std::filesystem::path(canonicalPath).stem().string();
        Renderer::Material material(fallbackStem.empty() ? "Material" : fallbackStem);
        if (!material.DeserialiseFromMemory(bytes, fallbackStem))
        {
            return std::nullopt;
        }
        return std::optional<Renderer::Material>(std::move(material));
    }

    std::optional<Renderer::Shader> AssetLoader<Renderer::Shader>::Load(
        [[maybe_unused]] const AssetLoadContext& context,
        std::span<const std::byte> bytes,
        [[maybe_unused]] std::string_view canonicalPath
    )
    {
        if (bytes.empty())
        {
            return std::nullopt;
        }

        const std::byte* bytecodePtr = bytes.data();
        size_t bytecodeSize          = bytes.size();

        // Strip leading 64-byte S3SC ShaderCacheHeader when loading cooked .cso payloads from Shaders.3da
        if (bytes.size() > sizeof(Renderer::ShaderCacheHeader))
        {
            Renderer::ShaderCacheHeader cacheHeader{};
            std::memcpy(&cacheHeader, bytes.data(), sizeof(Renderer::ShaderCacheHeader));
            if (cacheHeader.magic[0] == 'S' && cacheHeader.magic[1] == '3' &&
                cacheHeader.magic[2] == 'S' && cacheHeader.magic[3] == 'C')
            {
                if (cacheHeader.bytecodeSize == 0 ||
                    sizeof(Renderer::ShaderCacheHeader) + cacheHeader.bytecodeSize > bytes.size())
                {
                    return std::nullopt;
                }
                bytecodePtr  = bytes.data() + sizeof(Renderer::ShaderCacheHeader);
                bytecodeSize = static_cast<size_t>(cacheHeader.bytecodeSize);
            }
        }

        try
        {
            Renderer::Shader shader;
            shader.LoadFromBytecode(bytecodePtr, bytecodeSize);
            return std::optional<Renderer::Shader>(std::move(shader));
        }
        catch (const std::exception& e)
        {
            Core::Logger::LogError(std::format("[Assets] Failed to load shader bytecode '{}': {}", canonicalPath, e.what()));
            return std::nullopt;
        }
    }
}
