// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace Sandbox3D::Engine
{
    class Scene;

    inline constexpr uint32_t SceneBinaryFormatVersion = 1u;

    enum class SceneEntityKind : uint32_t
    {
        Base          = 0u,
        Body          = 1u,
        StaticBody    = 2u,
        RigidBody     = 3u,
        Character     = 4u,
        CelestialBody = 5u,
        Star          = 6u,
        Planetoid     = 7u,
        Camera        = 8u,
        Light         = 9u
    };

    enum class SceneColliderKind : uint32_t
    {
        None    = 0u,
        Box     = 1u,
        Sphere  = 2u,
        Capsule = 3u
    };

    enum class SceneComponentFlags : uint32_t
    {
        None          = 0u,
        Body          = 1u << 0u,
        OrbitState    = 1u << 1u,
        RigidBody     = 1u << 2u,
        Character     = 1u << 3u,
        CelestialBody = 1u << 4u,
        Star          = 1u << 5u,
        Planetoid     = 1u << 6u,
        Camera        = 1u << 7u,
        Light         = 1u << 8u
    };

#pragma pack(push, 1)
    // Fixed 64-byte header written at offset 0 of cooked S3SC (.scene / World.3da) payloads
    struct SceneBinaryHeader
    {
        char     magic[4]{ 'S', '3', 'S', 'C' };
        uint32_t version{ SceneBinaryFormatVersion };
        uint32_t objectCount{ 0u };
        uint32_t sceneNameLength{ 0u };
        double   orbitalEpochSeconds{ 0.0 };
        double   orbitalTimeScale{ 1.0 };
        uint32_t cameraSerializedId{ 0u };
        uint32_t characterSerializedId{ 0u };
        uint32_t sunLightSerializedId{ 0u };
        uint32_t starSerializedId{ 0u };
        uint8_t  reserved[16]{};
    };
#pragma pack(pop)

    static_assert(sizeof(SceneBinaryHeader) == 64, "SceneBinaryHeader must be exactly 64 bytes.");

    // Binary serialiser and loader for Scene hierarchies across loose .scene files and packed World.3da archives
    class SceneSerialiser final
    {
    public:
        SceneSerialiser() = delete;

        [[nodiscard]] static std::vector<std::byte> SerialiseToBinary(const Scene& scene);
        [[nodiscard]] static bool DeserialiseFromBinary(Scene& outScene, std::span<const std::byte> bytes);

        [[nodiscard]] static bool SaveToFile(const Scene& scene, const std::filesystem::path& filePath);
        [[nodiscard]] static bool LoadFromFile(Scene& outScene, const std::filesystem::path& filePath);
        [[nodiscard]] static bool LoadFromAsset(Scene& outScene, std::string_view logicalScenePath);
    };
}
