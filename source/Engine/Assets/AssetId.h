// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace Sandbox3D::Engine
{
    // Strictly sorted distribution archive categories matching the .3da specification
    enum class ArchiveCategory : uint32_t
    {
        Shaders   = 0,
        Materials = 1,
        Meshes    = 2,
        Textures  = 3,
        Terrain   = 4,
        Physics   = 5,
        Audio     = 6,
        Fonts     = 7,
        Interface = 8,
        Scenes    = 9,
        Count     = 10,
        Unknown   = 0xFFFFFFFFu
    };

    // Indicates whether a category uses two-digit multi-volume shard suffixes (e.g. Meshes01.3da)
    [[nodiscard]] constexpr bool IsArchiveCategorySharded(ArchiveCategory category) noexcept
    {
        switch (category)
        {
        case ArchiveCategory::Meshes:
        case ArchiveCategory::Textures:
        case ArchiveCategory::Terrain:
        case ArchiveCategory::Audio:
            return true;
        default:
            return false;
        }
    }

    // Returns the canonical base stem for a .3da archive category
    [[nodiscard]] constexpr std::string_view GetArchiveCategoryBaseName(ArchiveCategory category) noexcept
    {
        switch (category)
        {
        case ArchiveCategory::Shaders:   return "Shaders";
        case ArchiveCategory::Materials: return "Materials";
        case ArchiveCategory::Meshes:    return "Meshes";
        case ArchiveCategory::Textures:  return "Textures";
        case ArchiveCategory::Terrain:   return "Terrain";
        case ArchiveCategory::Physics:   return "Physics";
        case ArchiveCategory::Audio:     return "Audio";
        case ArchiveCategory::Fonts:     return "Fonts";
        case ArchiveCategory::Interface: return "Interface";
        case ArchiveCategory::Scenes:    return "Scenes";
        default:                         return "Unknown";
        }
    }

    namespace Detail
    {
        constexpr uint64_t Fnv1aOffsetBasis64 = 14695981039346656037ull;
        constexpr uint64_t Fnv1aPrime64       = 1099511628211ull;

        [[nodiscard]] constexpr char ToLowerAscii(char ch) noexcept
        {
            constexpr char asciiCaseOffset = 'a' - 'A';
            if (ch >= 'A' && ch <= 'Z')
            {
                return static_cast<char>(ch + asciiCaseOffset);
            }
            return ch;
        }

        [[nodiscard]] constexpr bool StartsWithIgnoreCase(std::string_view text, std::string_view prefix) noexcept
        {
            if (text.size() < prefix.size())
            {
                return false;
            }
            for (size_t i = 0; i < prefix.size(); ++i)
            {
                if (ToLowerAscii(text[i]) != ToLowerAscii(prefix[i]))
                {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] constexpr bool EqualsIgnoreCase(std::string_view lhs, std::string_view rhs) noexcept
        {
            if (lhs.size() != rhs.size())
            {
                return false;
            }
            return StartsWithIgnoreCase(lhs, rhs);
        }

        // Strips workspace mount prefixes and leading separators so logical paths hash identically across modes
        [[nodiscard]] constexpr std::string_view StripWorkspacePrefixes(std::string_view rawPath) noexcept
        {
            while (!rawPath.empty())
            {
                if (rawPath.front() == '/' || rawPath.front() == '\\')
                {
                    rawPath.remove_prefix(1);
                    continue;
                }
                if (rawPath.size() >= 2 && rawPath[0] == '.' && (rawPath[1] == '/' || rawPath[1] == '\\'))
                {
                    rawPath.remove_prefix(2);
                    continue;
                }
                break;
            }

            constexpr std::string_view resourcesSlash = "resources/";
            constexpr std::string_view resourcesBack  = "resources\\";
            if (StartsWithIgnoreCase(rawPath, resourcesSlash) || StartsWithIgnoreCase(rawPath, resourcesBack))
            {
                rawPath.remove_prefix(resourcesSlash.size());
            }
            else
            {
                constexpr std::string_view sourceShadersSlash = "source/shaders/";
                constexpr std::string_view sourceShadersBack  = "source\\shaders\\";
                constexpr std::string_view sourcePrefix       = "source/";
                if (StartsWithIgnoreCase(rawPath, sourceShadersSlash) || StartsWithIgnoreCase(rawPath, sourceShadersBack))
                {
                    rawPath.remove_prefix(sourcePrefix.size());
                }
            }

            while (!rawPath.empty() && (rawPath.front() == '/' || rawPath.front() == '\\'))
            {
                rawPath.remove_prefix(1);
            }

            return rawPath;
        }
    }

    // Classifies an asset file path or extension into its target .3da archive category
    [[nodiscard]] constexpr ArchiveCategory ClassifyAssetExtension(std::string_view pathOrExtension) noexcept
    {
        if (pathOrExtension.empty())
        {
            return ArchiveCategory::Unknown;
        }

        const size_t dotPos = pathOrExtension.find_last_of('.');
        const size_t sepPos = pathOrExtension.find_last_of("/\\");
        if (dotPos == std::string_view::npos || (sepPos != std::string_view::npos && dotPos < sepPos))
        {
            return ArchiveCategory::Unknown;
        }

        const std::string_view ext = pathOrExtension.substr(dotPos);
        if (Detail::EqualsIgnoreCase(ext, ".hlsl") ||
            Detail::EqualsIgnoreCase(ext, ".hlsli") ||
            Detail::EqualsIgnoreCase(ext, ".cso"))
        {
            return ArchiveCategory::Shaders;
        }
        if (Detail::EqualsIgnoreCase(ext, ".mat"))
        {
            return ArchiveCategory::Materials;
        }
        if (Detail::EqualsIgnoreCase(ext, ".mesh"))
        {
            return ArchiveCategory::Meshes;
        }
        if (Detail::EqualsIgnoreCase(ext, ".dds"))
        {
            return ArchiveCategory::Textures;
        }
        if (Detail::EqualsIgnoreCase(ext, ".trn"))
        {
            return ArchiveCategory::Terrain;
        }
        if (Detail::EqualsIgnoreCase(ext, ".col"))
        {
            return ArchiveCategory::Physics;
        }
        if (Detail::EqualsIgnoreCase(ext, ".aud") || Detail::EqualsIgnoreCase(ext, ".wav"))
        {
            return ArchiveCategory::Audio;
        }
        if (Detail::EqualsIgnoreCase(ext, ".ttf"))
        {
            return ArchiveCategory::Fonts;
        }
        if (Detail::EqualsIgnoreCase(ext, ".ui") || Detail::EqualsIgnoreCase(ext, ".loc"))
        {
            return ArchiveCategory::Interface;
        }
        if (Detail::EqualsIgnoreCase(ext, ".scene") || Detail::EqualsIgnoreCase(ext, ".prefab"))
        {
            return ArchiveCategory::Scenes;
        }

        return ArchiveCategory::Unknown;
    }

    // Returns true if the given path carries a runtime-supported asset extension
    [[nodiscard]] constexpr bool IsSupportedAssetPath(std::string_view path) noexcept
    {
        return ClassifyAssetExtension(path) != ArchiveCategory::Unknown;
    }

    // Normalises an asset path to lowercase forward-slash canonical form (e.g. "entities/character.mesh")
    [[nodiscard]] inline std::string CanonicaliseAssetPath(std::string_view rawPath)
    {
        std::string_view trimmed = Detail::StripWorkspacePrefixes(rawPath);
        while (!trimmed.empty() && (trimmed.back() == '/' || trimmed.back() == '\\'))
        {
            trimmed.remove_suffix(1);
        }

        std::string result;
        result.reserve(trimmed.size());

        bool previousWasSeparator = false;
        for (const char ch : trimmed)
        {
            const bool isSep = (ch == '/' || ch == '\\');
            if (isSep)
            {
                if (!previousWasSeparator && !result.empty())
                {
                    result.push_back('/');
                }
                previousWasSeparator = true;
            }
            else
            {
                result.push_back(Detail::ToLowerAscii(ch));
                previousWasSeparator = false;
            }
        }

        return result;
    }

    // Evaluates the 64-bit FNV-1a hash of a canonicalised logical asset path at compile time or runtime
    [[nodiscard]] constexpr uint64_t ComputeAssetPathHash(std::string_view rawPath) noexcept
    {
        std::string_view trimmed = Detail::StripWorkspacePrefixes(rawPath);
        while (!trimmed.empty() && (trimmed.back() == '/' || trimmed.back() == '\\'))
        {
            trimmed.remove_suffix(1);
        }

        if (trimmed.empty())
        {
            return 0;
        }

        uint64_t hash = Detail::Fnv1aOffsetBasis64;
        bool previousWasSeparator = false;
        bool emittedAny = false;

        for (const char ch : trimmed)
        {
            const bool isSep = (ch == '/' || ch == '\\');
            if (isSep)
            {
                if (!previousWasSeparator && emittedAny)
                {
                    hash ^= static_cast<uint64_t>(static_cast<uint8_t>('/'));
                    hash *= Detail::Fnv1aPrime64;
                }
                previousWasSeparator = true;
            }
            else
            {
                const char lower = Detail::ToLowerAscii(ch);
                hash ^= static_cast<uint64_t>(static_cast<uint8_t>(lower));
                hash *= Detail::Fnv1aPrime64;
                previousWasSeparator = false;
                emittedAny = true;
            }
        }

        return emittedAny ? hash : 0;
    }

    // Persistent 64-bit FNV-1a asset identifier used across .3da archives, material records, and lookups
    class AssetId final
    {
    public:
        static constexpr uint64_t InvalidValue = 0;

        constexpr AssetId() noexcept = default;
        explicit constexpr AssetId(uint64_t rawHash) noexcept
            : m_value(rawHash)
        {
        }

        [[nodiscard]] static constexpr AssetId FromPath(std::string_view path) noexcept
        {
            return AssetId(ComputeAssetPathHash(path));
        }

        [[nodiscard]] constexpr uint64_t Value() const noexcept { return m_value; }
        [[nodiscard]] constexpr bool IsValid() const noexcept { return m_value != InvalidValue; }
        explicit constexpr operator bool() const noexcept { return IsValid(); }

        constexpr auto operator<=>(const AssetId&) const noexcept = default;

    private:
        uint64_t m_value{ InvalidValue };
    };

    static_assert(sizeof(AssetId) == sizeof(uint64_t), "AssetId must be exactly 8 bytes.");
}

template<>
struct std::hash<Sandbox3D::Engine::AssetId>
{
    [[nodiscard]] constexpr size_t operator()(const Sandbox3D::Engine::AssetId& id) const noexcept
    {
        return static_cast<size_t>(id.Value());
    }
};
