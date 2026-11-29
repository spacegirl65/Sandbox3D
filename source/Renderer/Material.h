// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "Maths/Maths.h"
#include "Engine/AssetHandle.h"
#include "Engine/AssetId.h"
#include "Engine/LightChannel.h"

#include <d3d12.h>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Sandbox3D::Renderer
{
    class Texture;
    using Engine::LightChannel;

    // Bitmask flags encoded inside cooked binary S3MT material records
    enum class MaterialBinaryFlags : uint32_t
    {
        None        = 0u,
        Wireframe   = 1u << 0u,
        Transparent = 1u << 1u,
        Unlit       = 1u << 2u
    };

    // Identifies built-in or custom shader pipelines inside binary S3MT material records
    enum class MaterialShaderKind : uint32_t
    {
        StandardPBR = 0u,
        Unlit       = 1u,
        Terrain     = 2u,
        Custom      = 3u
    };

#pragma pack(push, 1)
    // Fixed 96-byte binary material record (S3MT) packed into Materials.3da on project export
    struct MaterialBinaryRecord
    {
        char     magic[4]{ 'S', '3', 'M', 'T' };
        uint32_t version{ 1u };
        float    albedo[4]{ 1.0f, 1.0f, 1.0f, 1.0f };
        float    roughness{ 0.5f };
        float    metallic{ 0.0f };
        float    specular{ 0.5f };
        uint32_t flags{ 0u };
        float    emissive[3]{ 0.0f, 0.0f, 0.0f };
        uint32_t lightChannels{ LightChannel::Default };
        uint32_t shaderKind{ static_cast<uint32_t>(MaterialShaderKind::StandardPBR) };
        uint32_t reserved0{ 0u };
        uint64_t shaderAssetId{ 0ull };
        uint64_t albedoTextureId{ 0ull };
        uint64_t normalTextureId{ 0ull };
        uint64_t roughnessTextureId{ 0ull };
    };
#pragma pack(pop)

    static_assert(sizeof(MaterialBinaryRecord) == 96, "MaterialBinaryRecord must be exactly 96 bytes.");

    // Represents optical surface reflectance, shading attributes, and texture mapping for rendered entities
    class Material
    {
    public:
        explicit Material(std::string_view name = "DefaultMaterial");
        Material(const Maths::Vec4& albedo, float roughness = 0.5f, float metallic = 0.0f, std::string_view name = "Material");
        virtual ~Material() = default;

        Material(const Material&) = default;
        Material& operator=(const Material&) = default;
        Material(Material&&) noexcept = default;
        Material& operator=(Material&&) noexcept = default;

        // Identification & metadata
        [[nodiscard]] uint32_t GetId() const noexcept { return m_id; }
        [[nodiscard]] const std::string& GetName() const noexcept { return m_name; }
        void SetName(std::string_view name) { m_name = name; }

        // Surface reflectance properties
        [[nodiscard]] const Maths::Vec4& GetAlbedo() const noexcept { return m_albedo; }
        void SetAlbedo(const Maths::Vec4& albedo) noexcept { m_albedo = albedo; }
        void SetAlbedo(float r, float g, float b, float a = 1.0f) noexcept { m_albedo = Maths::Vec4(r, g, b, a); }

        [[nodiscard]] float GetRoughness() const noexcept { return m_roughness; }
        void SetRoughness(float roughness) noexcept { m_roughness = Maths::Clamp(roughness, 0.0f, 1.0f); }

        [[nodiscard]] float GetMetallic() const noexcept { return m_metallic; }
        void SetMetallic(float metallic) noexcept { m_metallic = Maths::Clamp(metallic, 0.0f, 1.0f); }

        [[nodiscard]] float GetSpecular() const noexcept { return m_specular; }
        void SetSpecular(float specular) noexcept { m_specular = Maths::Clamp(specular, 0.0f, 1.0f); }

        [[nodiscard]] const Maths::Vec3& GetEmissive() const noexcept { return m_emissive; }
        void SetEmissive(const Maths::Vec3& emissive) noexcept { m_emissive = emissive; }
        void SetEmissive(float r, float g, float b) noexcept { m_emissive = Maths::Vec3(r, g, b); }

        // Texture resource paths, persistent AssetIds, and runtime generational handles
        [[nodiscard]] const std::string& GetAlbedoTexturePath() const noexcept { return m_albedoTexturePath; }
        void SetAlbedoTexturePath(std::string_view path);
        [[nodiscard]] Engine::AssetId GetAlbedoTextureId() const noexcept { return m_albedoTextureId; }
        void SetAlbedoTextureId(Engine::AssetId id) noexcept { m_albedoTextureId = id; }
        [[nodiscard]] Engine::AssetHandle<Texture> GetAlbedoTexture() const noexcept { return m_albedoTexture; }
        void SetAlbedoTexture(Engine::AssetHandle<Texture> handle) noexcept { m_albedoTexture = handle; }
        [[nodiscard]] bool HasAlbedoTexture() const noexcept
        {
            return !m_albedoTexturePath.empty() || m_albedoTexture.IsValid() || m_albedoTextureId.IsValid();
        }

        [[nodiscard]] const std::string& GetNormalTexturePath() const noexcept { return m_normalTexturePath; }
        void SetNormalTexturePath(std::string_view path);
        [[nodiscard]] Engine::AssetId GetNormalTextureId() const noexcept { return m_normalTextureId; }
        void SetNormalTextureId(Engine::AssetId id) noexcept { m_normalTextureId = id; }
        [[nodiscard]] Engine::AssetHandle<Texture> GetNormalTexture() const noexcept { return m_normalTexture; }
        void SetNormalTexture(Engine::AssetHandle<Texture> handle) noexcept { m_normalTexture = handle; }
        [[nodiscard]] bool HasNormalTexture() const noexcept
        {
            return !m_normalTexturePath.empty() || m_normalTexture.IsValid() || m_normalTextureId.IsValid();
        }

        [[nodiscard]] const std::string& GetRoughnessTexturePath() const noexcept { return m_roughnessTexturePath; }
        void SetRoughnessTexturePath(std::string_view path);
        [[nodiscard]] Engine::AssetId GetRoughnessTextureId() const noexcept { return m_roughnessTextureId; }
        void SetRoughnessTextureId(Engine::AssetId id) noexcept { m_roughnessTextureId = id; }
        [[nodiscard]] Engine::AssetHandle<Texture> GetRoughnessTexture() const noexcept { return m_roughnessTexture; }
        void SetRoughnessTexture(Engine::AssetHandle<Texture> handle) noexcept { m_roughnessTexture = handle; }
        [[nodiscard]] bool HasRoughnessTexture() const noexcept
        {
            return !m_roughnessTexturePath.empty() || m_roughnessTexture.IsValid() || m_roughnessTextureId.IsValid();
        }

        // Shading flags
        [[nodiscard]] bool IsWireframe() const noexcept { return m_isWireframe; }
        void SetWireframe(bool wireframe) noexcept { m_isWireframe = wireframe; }

        [[nodiscard]] bool IsTransparent() const noexcept { return m_isTransparent || m_albedo.w < 1.0f; }
        void SetTransparent(bool transparent) noexcept { m_isTransparent = transparent; }

        [[nodiscard]] bool IsUnlit() const noexcept { return m_isUnlit || m_shaderName == "Unlit"; }
        [[nodiscard]] bool IsTerrain() const noexcept { return m_shaderName == "Terrain"; }
        void SetUnlit(bool unlit) noexcept
        {
            m_isUnlit = unlit;
            if (unlit)
            {
                m_shaderName = "Unlit";
            }
        }

        // Shader configuration (combined HLSL file containing VSMain and PSMain)
        [[nodiscard]] const std::string& GetShaderName() const noexcept { return m_shaderName; }
        void SetShaderName(std::string_view shaderName);
        [[nodiscard]] Engine::AssetId GetShaderAssetId() const noexcept { return m_shaderAssetId; }

        // Lighting channel configuration
        [[nodiscard]] uint32_t GetLightChannels() const noexcept { return m_lightChannels; }
        void SetLightChannels(uint32_t channels) noexcept { m_lightChannels = channels; }

        // Descriptor table access for materials managing custom GPU descriptor tables
        [[nodiscard]] virtual bool HasDescriptorHeap() const noexcept { return false; }
        [[nodiscard]] virtual ID3D12DescriptorHeap* GetDescriptorHeap() const noexcept { return nullptr; }
        [[nodiscard]] virtual D3D12_GPU_DESCRIPTOR_HANDLE GetGpuDescriptorTable() const noexcept { return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 }; }

        // Human-readable .mat text serialisation (Editor authoring) and binary S3MT serialisation (Exported .3da)
        [[nodiscard]] std::string SerialiseToText() const;
        [[nodiscard]] bool DeserialiseFromText(std::string_view text, std::string_view fallbackName = {});
        [[nodiscard]] bool SaveToTextFile(const std::filesystem::path& filePath) const;

        [[nodiscard]] MaterialBinaryRecord ToBinaryRecord() const noexcept;
        [[nodiscard]] std::vector<std::byte> SerialiseToBinary() const;
        [[nodiscard]] bool DeserialiseFromBinary(std::span<const std::byte> data, std::string_view fallbackName = {}) noexcept;

        // Auto-detects binary S3MT vs human-readable key-value text from an arbitrary memory view or file
        [[nodiscard]] bool DeserialiseFromMemory(std::span<const std::byte> data, std::string_view fallbackName = {});
        [[nodiscard]] static std::shared_ptr<Material> LoadFromText(std::string_view text, std::string_view fallbackName = {});
        [[nodiscard]] static std::shared_ptr<Material> LoadFromBinary(std::span<const std::byte> data, std::string_view fallbackName = {}) noexcept;
        [[nodiscard]] static std::shared_ptr<Material> LoadFromMemory(std::span<const std::byte> data, std::string_view fallbackName = {});
        [[nodiscard]] static std::shared_ptr<Material> LoadFromFile(const std::filesystem::path& filePath);

        // Preset factory methods
        [[nodiscard]] static std::shared_ptr<Material> CreateDefault();
        [[nodiscard]] static std::shared_ptr<Material> CreateTerrain();
        [[nodiscard]] static std::shared_ptr<Material> CreateMetal(const Maths::Vec4& albedo, float roughness = 0.2f, std::string_view name = "MetalMaterial");
        [[nodiscard]] static std::shared_ptr<Material> CreateDielectric(const Maths::Vec4& albedo, float roughness = 0.5f, std::string_view name = "DielectricMaterial");
        [[nodiscard]] static std::shared_ptr<Material> CreateEmissive(const Maths::Vec3& emissive, float intensity = 1.0f, std::string_view name = "EmissiveMaterial");
        [[nodiscard]] static std::shared_ptr<Material> CreateUnlit(const Maths::Vec4& albedo = Maths::Vec4(1.0f, 1.0f, 1.0f, 1.0f), std::string_view name = "UnlitMaterial");

    protected:
        uint32_t                     m_id{ GenerateNextId() };
        std::string                  m_name;
        Maths::Vec4                  m_albedo{ 1.0f, 1.0f, 1.0f, 1.0f };
        float                        m_roughness{ 0.5f };
        float                        m_metallic{ 0.0f };
        float                        m_specular{ 0.5f };
        Maths::Vec3                  m_emissive{ 0.0f, 0.0f, 0.0f };
        std::string                  m_albedoTexturePath{};
        std::string                  m_normalTexturePath{};
        std::string                  m_roughnessTexturePath{};
        Engine::AssetId              m_albedoTextureId{};
        Engine::AssetId              m_normalTextureId{};
        Engine::AssetId              m_roughnessTextureId{};
        Engine::AssetHandle<Texture> m_albedoTexture{};
        Engine::AssetHandle<Texture> m_normalTexture{};
        Engine::AssetHandle<Texture> m_roughnessTexture{};
        bool                         m_isWireframe{ false };
        bool                         m_isTransparent{ false };
        bool                         m_isUnlit{ false };
        std::string                  m_shaderName{ "StandardPBR" };
        Engine::AssetId              m_shaderAssetId{ Engine::AssetId::FromPath("shaders/StandardPBR.hlsl") };
        uint32_t                     m_lightChannels{ LightChannel::Default };

    private:
        static uint32_t GenerateNextId() noexcept;
    };
}

