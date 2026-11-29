// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Material.h"
#include "Engine/MappedFile.h"

#include <atomic>
#include <charconv>
#include <cstring>
#include <format>
#include <fstream>
#include <sstream>

namespace Sandbox3D::Renderer
{
    namespace
    {
        constexpr uint32_t MaterialBinaryFormatVersion = 1u;

        [[nodiscard]] std::string_view TrimWhitespace(std::string_view text) noexcept
        {
            while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r' || text.front() == '\n'))
            {
                text.remove_prefix(1);
            }
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n'))
            {
                text.remove_suffix(1);
            }
            return text;
        }

        [[nodiscard]] bool ParseFloatToken(std::string_view token, float& outValue) noexcept
        {
            token = TrimWhitespace(token);
            if (token.empty())
            {
                return false;
            }
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), outValue);
            return ec == std::errc{} && ptr == (token.data() + token.size());
        }

        [[nodiscard]] bool ParseCommaFloats(std::string_view value, float* outValues, size_t expectedCount) noexcept
        {
            size_t parsed = 0;
            size_t cursor = 0;
            while (cursor <= value.size() && parsed < expectedCount)
            {
                const size_t commaPos = value.find(',', cursor);
                const std::string_view part = (commaPos == std::string_view::npos)
                    ? value.substr(cursor)
                    : value.substr(cursor, commaPos - cursor);

                if (!ParseFloatToken(part, outValues[parsed]))
                {
                    return false;
                }
                ++parsed;

                if (commaPos == std::string_view::npos)
                {
                    break;
                }
                cursor = commaPos + 1;
            }
            return parsed == expectedCount;
        }

        [[nodiscard]] Engine::AssetId ResolveShaderAssetId(std::string_view shaderName)
        {
            if (shaderName.empty())
            {
                return Engine::AssetId{};
            }
            if (shaderName.find('/') != std::string_view::npos || shaderName.find('\\') != std::string_view::npos)
            {
                return Engine::AssetId::FromPath(shaderName);
            }
            if (Engine::Detail::EqualsIgnoreCase(shaderName.substr(shaderName.size() >= 5 ? shaderName.size() - 5 : 0), ".hlsl"))
            {
                return Engine::AssetId::FromPath(std::format("shaders/{}", shaderName));
            }
            return Engine::AssetId::FromPath(std::format("shaders/{}.hlsl", shaderName));
        }

        [[nodiscard]] std::string FormatLightChannels(uint32_t mask)
        {
            if (mask == LightChannel::None)
            {
                return "None";
            }
            if (mask == LightChannel::All)
            {
                return "All";
            }

            std::string result;
            uint32_t remaining = mask;
            for (const auto& desc : LightChannel::NamedChannels)
            {
                if ((remaining & desc.bit) != 0u)
                {
                    if (!result.empty())
                    {
                        result += " | ";
                    }
                    result += desc.name;
                    remaining &= ~desc.bit;
                }
            }

            if (remaining != 0u)
            {
                if (!result.empty())
                {
                    result += " | ";
                }
                result += std::to_string(remaining);
            }

            return result.empty() ? std::string("None") : result;
        }

        [[nodiscard]] uint32_t ParseLightChannels(std::string_view text) noexcept
        {
            text = TrimWhitespace(text);
            if (text.empty() || Engine::Detail::EqualsIgnoreCase(text, "None"))
            {
                return LightChannel::None;
            }
            if (Engine::Detail::EqualsIgnoreCase(text, "All"))
            {
                return LightChannel::All;
            }

            uint32_t mask = 0u;
            size_t cursor = 0;
            while (cursor <= text.size())
            {
                const size_t sepPos = text.find_first_of("|,", cursor);
                const std::string_view token = TrimWhitespace(
                    sepPos == std::string_view::npos ? text.substr(cursor) : text.substr(cursor, sepPos - cursor)
                );

                if (!token.empty())
                {
                    bool matchedNamed = false;
                    for (const auto& desc : LightChannel::NamedChannels)
                    {
                        if (Engine::Detail::EqualsIgnoreCase(token, desc.name))
                        {
                            mask |= desc.bit;
                            matchedNamed = true;
                            break;
                        }
                    }

                    if (!matchedNamed)
                    {
                        uint32_t numericBits = 0u;
                        const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), numericBits);
                        if (ec == std::errc{} && ptr == (token.data() + token.size()))
                        {
                            mask |= numericBits;
                        }
                    }
                }

                if (sepPos == std::string_view::npos)
                {
                    break;
                }
                cursor = sepPos + 1;
            }

            return mask;
        }

        [[nodiscard]] std::string FormatMaterialFlags(bool wireframe, bool transparent, bool unlit)
        {
            std::string result;
            const auto appendFlag = [&](std::string_view flagName)
            {
                if (!result.empty())
                {
                    result += " | ";
                }
                result += flagName;
            };

            if (wireframe)
            {
                appendFlag("Wireframe");
            }
            if (transparent)
            {
                appendFlag("Transparent");
            }
            if (unlit)
            {
                appendFlag("Unlit");
            }

            return result.empty() ? std::string("None") : result;
        }
    }

    Material::Material(std::string_view name)
        : m_name(name)
    {
    }

    Material::Material(const Maths::Vec4& albedo, float roughness, float metallic, std::string_view name)
        : m_name(name)
        , m_albedo(albedo)
        , m_roughness(Maths::Clamp(roughness, 0.0f, 1.0f))
        , m_metallic(Maths::Clamp(metallic, 0.0f, 1.0f))
    {
    }

    uint32_t Material::GenerateNextId() noexcept
    {
        static std::atomic<uint32_t> s_nextId{ 1 };
        return s_nextId.fetch_add(1, std::memory_order_relaxed);
    }

    void Material::SetAlbedoTexturePath(std::string_view path)
    {
        m_albedoTexturePath = path.empty() ? std::string{} : Engine::CanonicaliseAssetPath(path);
        m_albedoTextureId   = Engine::AssetId::FromPath(m_albedoTexturePath);
    }

    void Material::SetNormalTexturePath(std::string_view path)
    {
        m_normalTexturePath = path.empty() ? std::string{} : Engine::CanonicaliseAssetPath(path);
        m_normalTextureId   = Engine::AssetId::FromPath(m_normalTexturePath);
    }

    void Material::SetRoughnessTexturePath(std::string_view path)
    {
        m_roughnessTexturePath = path.empty() ? std::string{} : Engine::CanonicaliseAssetPath(path);
        m_roughnessTextureId   = Engine::AssetId::FromPath(m_roughnessTexturePath);
    }

    void Material::SetShaderName(std::string_view shaderName)
    {
        m_shaderName    = shaderName;
        m_shaderAssetId = ResolveShaderAssetId(m_shaderName);
    }

    std::string Material::SerialiseToText() const
    {
        std::ostringstream out;
        out << std::format("name = {}\n", m_name);
        out << std::format("shader = {}\n", m_shaderName);
        out << std::format("albedo = {:.6g}, {:.6g}, {:.6g}, {:.6g}\n", m_albedo.x, m_albedo.y, m_albedo.z, m_albedo.w);
        out << std::format("roughness = {:.6g}\n", m_roughness);
        out << std::format("metallic = {:.6g}\n", m_metallic);
        out << std::format("specular = {:.6g}\n", m_specular);
        out << std::format("emissive = {:.6g}, {:.6g}, {:.6g}\n", m_emissive.x, m_emissive.y, m_emissive.z);
        out << std::format("light_channels = {}\n", FormatLightChannels(m_lightChannels));
        out << std::format("flags = {}\n", FormatMaterialFlags(m_isWireframe, m_isTransparent, m_isUnlit));

        if (!m_albedoTexturePath.empty())
        {
            out << std::format("albedo_texture = {}\n", m_albedoTexturePath);
        }
        if (!m_normalTexturePath.empty())
        {
            out << std::format("normal_texture = {}\n", m_normalTexturePath);
        }
        if (!m_roughnessTexturePath.empty())
        {
            out << std::format("roughness_texture = {}\n", m_roughnessTexturePath);
        }

        return out.str();
    }

    bool Material::DeserialiseFromText(std::string_view text, std::string_view fallbackName)
    {
        if (text.empty())
        {
            return false;
        }

        if (!fallbackName.empty())
        {
            m_name = fallbackName;
        }

        m_albedoTexturePath.clear();
        m_normalTexturePath.clear();
        m_roughnessTexturePath.clear();
        m_albedoTextureId    = Engine::AssetId{};
        m_normalTextureId    = Engine::AssetId{};
        m_roughnessTextureId = Engine::AssetId{};
        m_albedoTexture      = Engine::AssetHandle<Texture>::Invalid();
        m_normalTexture      = Engine::AssetHandle<Texture>::Invalid();
        m_roughnessTexture   = Engine::AssetHandle<Texture>::Invalid();
        m_isWireframe        = false;
        m_isTransparent      = false;
        m_isUnlit            = false;

        bool parsedAnyKey = false;
        size_t lineStart  = 0;

        while (lineStart <= text.size())
        {
            const size_t newlinePos = text.find('\n', lineStart);
            std::string_view line = (newlinePos == std::string_view::npos)
                ? text.substr(lineStart)
                : text.substr(lineStart, newlinePos - lineStart);

            // Strip trailing line comments starting with # or //
            if (const size_t hashComment = line.find('#'); hashComment != std::string_view::npos)
            {
                line = line.substr(0, hashComment);
            }
            if (const size_t slashComment = line.find("//"); slashComment != std::string_view::npos)
            {
                line = line.substr(0, slashComment);
            }

            line = TrimWhitespace(line);
            if (!line.empty())
            {
                const size_t eqPos = line.find('=');
                if (eqPos == std::string_view::npos)
                {
                    return false;
                }

                const std::string_view key   = TrimWhitespace(line.substr(0, eqPos));
                const std::string_view value = TrimWhitespace(line.substr(eqPos + 1));

                if (Engine::Detail::EqualsIgnoreCase(key, "name"))
                {
                    m_name = value;
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "shader"))
                {
                    SetShaderName(value);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "albedo"))
                {
                    constexpr size_t rgbaComponents = 4;
                    float rgba[rgbaComponents]{};
                    if (!ParseCommaFloats(value, rgba, rgbaComponents))
                    {
                        return false;
                    }
                    SetAlbedo(rgba[0], rgba[1], rgba[2], rgba[3]);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "roughness"))
                {
                    float v = 0.0f;
                    if (!ParseFloatToken(value, v))
                    {
                        return false;
                    }
                    SetRoughness(v);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "metallic"))
                {
                    float v = 0.0f;
                    if (!ParseFloatToken(value, v))
                    {
                        return false;
                    }
                    SetMetallic(v);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "specular"))
                {
                    float v = 0.0f;
                    if (!ParseFloatToken(value, v))
                    {
                        return false;
                    }
                    SetSpecular(v);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "emissive"))
                {
                    constexpr size_t rgbComponents = 3;
                    float rgb[rgbComponents]{};
                    if (!ParseCommaFloats(value, rgb, rgbComponents))
                    {
                        return false;
                    }
                    SetEmissive(rgb[0], rgb[1], rgb[2]);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "light_channels"))
                {
                    SetLightChannels(ParseLightChannels(value));
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "flags"))
                {
                    m_isWireframe   = false;
                    m_isTransparent = false;
                    m_isUnlit       = false;

                    if (!Engine::Detail::EqualsIgnoreCase(value, "None"))
                    {
                        size_t flagCursor = 0;
                        while (flagCursor <= value.size())
                        {
                            const size_t sepPos = value.find_first_of("|,", flagCursor);
                            const std::string_view token = TrimWhitespace(
                                sepPos == std::string_view::npos ? value.substr(flagCursor) : value.substr(flagCursor, sepPos - flagCursor)
                            );

                            if (Engine::Detail::EqualsIgnoreCase(token, "Wireframe"))
                            {
                                m_isWireframe = true;
                            }
                            else if (Engine::Detail::EqualsIgnoreCase(token, "Transparent"))
                            {
                                m_isTransparent = true;
                            }
                            else if (Engine::Detail::EqualsIgnoreCase(token, "Unlit"))
                            {
                                SetUnlit(true);
                            }

                            if (sepPos == std::string_view::npos)
                            {
                                break;
                            }
                            flagCursor = sepPos + 1;
                        }
                    }
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "albedo_texture"))
                {
                    SetAlbedoTexturePath(value);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "normal_texture"))
                {
                    SetNormalTexturePath(value);
                    parsedAnyKey = true;
                }
                else if (Engine::Detail::EqualsIgnoreCase(key, "roughness_texture"))
                {
                    SetRoughnessTexturePath(value);
                    parsedAnyKey = true;
                }
            }

            if (newlinePos == std::string_view::npos)
            {
                break;
            }
            lineStart = newlinePos + 1;
        }

        return parsedAnyKey;
    }

    bool Material::SaveToTextFile(const std::filesystem::path& filePath) const
    {
        if (filePath.empty())
        {
            return false;
        }

        if (filePath.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(filePath.parent_path(), ec);
        }

        std::ofstream out(filePath, std::ios::binary | std::ios::trunc);
        if (!out.is_open())
        {
            return false;
        }

        const std::string text = SerialiseToText();
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        return out.good();
    }

    MaterialBinaryRecord Material::ToBinaryRecord() const noexcept
    {
        MaterialBinaryRecord record{};
        record.version       = MaterialBinaryFormatVersion;
        record.albedo[0]     = m_albedo.x;
        record.albedo[1]     = m_albedo.y;
        record.albedo[2]     = m_albedo.z;
        record.albedo[3]     = m_albedo.w;
        record.roughness     = m_roughness;
        record.metallic      = m_metallic;
        record.specular      = m_specular;
        record.emissive[0]   = m_emissive.x;
        record.emissive[1]   = m_emissive.y;
        record.emissive[2]   = m_emissive.z;
        record.lightChannels = m_lightChannels;

        uint32_t packedFlags = static_cast<uint32_t>(MaterialBinaryFlags::None);
        if (m_isWireframe)
        {
            packedFlags |= static_cast<uint32_t>(MaterialBinaryFlags::Wireframe);
        }
        if (m_isTransparent)
        {
            packedFlags |= static_cast<uint32_t>(MaterialBinaryFlags::Transparent);
        }
        if (m_isUnlit)
        {
            packedFlags |= static_cast<uint32_t>(MaterialBinaryFlags::Unlit);
        }
        record.flags = packedFlags;

        if (Engine::Detail::EqualsIgnoreCase(m_shaderName, "StandardPBR") ||
            Engine::Detail::EqualsIgnoreCase(m_shaderName, "Standard"))
        {
            record.shaderKind = static_cast<uint32_t>(MaterialShaderKind::StandardPBR);
        }
        else if (Engine::Detail::EqualsIgnoreCase(m_shaderName, "Unlit"))
        {
            record.shaderKind = static_cast<uint32_t>(MaterialShaderKind::Unlit);
        }
        else if (Engine::Detail::EqualsIgnoreCase(m_shaderName, "Terrain"))
        {
            record.shaderKind = static_cast<uint32_t>(MaterialShaderKind::Terrain);
        }
        else
        {
            record.shaderKind = static_cast<uint32_t>(MaterialShaderKind::Custom);
        }

        record.shaderAssetId      = m_shaderAssetId.Value();
        record.albedoTextureId    = m_albedoTextureId.Value();
        record.normalTextureId    = m_normalTextureId.Value();
        record.roughnessTextureId = m_roughnessTextureId.Value();
        return record;
    }

    std::vector<std::byte> Material::SerialiseToBinary() const
    {
        const MaterialBinaryRecord record = ToBinaryRecord();
        std::vector<std::byte> bytes(sizeof(MaterialBinaryRecord));
        std::memcpy(bytes.data(), &record, sizeof(MaterialBinaryRecord));
        return bytes;
    }

    bool Material::DeserialiseFromBinary(std::span<const std::byte> data, std::string_view fallbackName) noexcept
    {
        if (data.size() < sizeof(MaterialBinaryRecord))
        {
            return false;
        }

        MaterialBinaryRecord record{};
        std::memcpy(&record, data.data(), sizeof(MaterialBinaryRecord));
        if (record.magic[0] != 'S' || record.magic[1] != '3' || record.magic[2] != 'M' || record.magic[3] != 'T')
        {
            return false;
        }
        if (record.version != MaterialBinaryFormatVersion)
        {
            return false;
        }

        if (!fallbackName.empty())
        {
            m_name = fallbackName;
        }

        SetAlbedo(record.albedo[0], record.albedo[1], record.albedo[2], record.albedo[3]);
        SetRoughness(record.roughness);
        SetMetallic(record.metallic);
        SetSpecular(record.specular);
        SetEmissive(record.emissive[0], record.emissive[1], record.emissive[2]);
        SetLightChannels(record.lightChannels);

        m_isWireframe   = (record.flags & static_cast<uint32_t>(MaterialBinaryFlags::Wireframe)) != 0u;
        m_isTransparent = (record.flags & static_cast<uint32_t>(MaterialBinaryFlags::Transparent)) != 0u;
        m_isUnlit       = (record.flags & static_cast<uint32_t>(MaterialBinaryFlags::Unlit)) != 0u;

        switch (static_cast<MaterialShaderKind>(record.shaderKind))
        {
        case MaterialShaderKind::StandardPBR:
            m_shaderName = "StandardPBR";
            break;
        case MaterialShaderKind::Unlit:
            m_shaderName = "Unlit";
            break;
        case MaterialShaderKind::Terrain:
            m_shaderName = "Terrain";
            break;
        case MaterialShaderKind::Custom:
        default:
            m_shaderName.clear();
            break;
        }
        m_shaderAssetId = Engine::AssetId(record.shaderAssetId);

        // Cooked binary records omit plain-text paths and retain only 64-bit FNV-1a AssetIds
        m_albedoTexturePath.clear();
        m_normalTexturePath.clear();
        m_roughnessTexturePath.clear();
        m_albedoTextureId    = Engine::AssetId(record.albedoTextureId);
        m_normalTextureId    = Engine::AssetId(record.normalTextureId);
        m_roughnessTextureId = Engine::AssetId(record.roughnessTextureId);
        m_albedoTexture      = Engine::AssetHandle<Texture>::Invalid();
        m_normalTexture      = Engine::AssetHandle<Texture>::Invalid();
        m_roughnessTexture   = Engine::AssetHandle<Texture>::Invalid();
        return true;
    }

    bool Material::DeserialiseFromMemory(std::span<const std::byte> data, std::string_view fallbackName)
    {
        if (data.empty())
        {
            return false;
        }

        if (data.size() >= sizeof(MaterialBinaryRecord))
        {
            const auto* rawChars = reinterpret_cast<const char*>(data.data());
            if (rawChars[0] == 'S' && rawChars[1] == '3' && rawChars[2] == 'M' && rawChars[3] == 'T')
            {
                return DeserialiseFromBinary(data, fallbackName);
            }
        }

        const std::string_view textView(reinterpret_cast<const char*>(data.data()), data.size());
        return DeserialiseFromText(textView, fallbackName);
    }

    std::shared_ptr<Material> Material::LoadFromText(std::string_view text, std::string_view fallbackName)
    {
        auto material = std::make_shared<Material>(fallbackName.empty() ? "Material" : fallbackName);
        if (!material->DeserialiseFromText(text, fallbackName))
        {
            return nullptr;
        }
        return material;
    }

    std::shared_ptr<Material> Material::LoadFromBinary(std::span<const std::byte> data, std::string_view fallbackName) noexcept
    {
        auto material = std::make_shared<Material>(fallbackName.empty() ? "Material" : fallbackName);
        if (!material->DeserialiseFromBinary(data, fallbackName))
        {
            return nullptr;
        }
        return material;
    }

    std::shared_ptr<Material> Material::LoadFromMemory(std::span<const std::byte> data, std::string_view fallbackName)
    {
        auto material = std::make_shared<Material>(fallbackName.empty() ? "Material" : fallbackName);
        if (!material->DeserialiseFromMemory(data, fallbackName))
        {
            return nullptr;
        }
        return material;
    }

    std::shared_ptr<Material> Material::LoadFromFile(const std::filesystem::path& filePath)
    {
        const Engine::MappedFile mapped(filePath);
        if (!mapped.IsOpen() || mapped.IsEmpty())
        {
            return nullptr;
        }

        return LoadFromMemory(mapped.Bytes(), filePath.stem().string());
    }

    std::shared_ptr<Material> Material::CreateDefault()
    {
        auto mat = std::make_shared<Material>("DefaultMaterial");
        mat->SetShaderName("StandardPBR");
        mat->SetLightChannels(LightChannel::Default | LightChannel::Character);
        return mat;
    }

    std::shared_ptr<Material> Material::CreateTerrain()
    {
        auto mat = std::make_shared<Material>("TerrainMaterial");
        mat->SetShaderName("Terrain");
        mat->SetAlbedo(0.35f, 0.55f, 0.25f, 1.0f);
        mat->SetRoughness(0.85f);
        mat->SetMetallic(0.0f);
        mat->SetSpecular(0.2f);
        mat->SetLightChannels(LightChannel::Terrain);
        return mat;
    }

    std::shared_ptr<Material> Material::CreateMetal(const Maths::Vec4& albedo, float roughness, std::string_view name)
    {
        auto mat = std::make_shared<Material>(albedo, roughness, 1.0f, name);
        mat->SetSpecular(0.9f);
        return mat;
    }

    std::shared_ptr<Material> Material::CreateDielectric(const Maths::Vec4& albedo, float roughness, std::string_view name)
    {
        auto mat = std::make_shared<Material>(albedo, roughness, 0.0f, name);
        mat->SetSpecular(0.5f);
        return mat;
    }

    std::shared_ptr<Material> Material::CreateEmissive(const Maths::Vec3& emissive, float intensity, std::string_view name)
    {
        auto mat = std::make_shared<Material>(name);
        mat->SetAlbedo(0.0f, 0.0f, 0.0f, 1.0f);
        mat->SetEmissive(emissive * intensity);
        mat->SetRoughness(1.0f);
        mat->SetMetallic(0.0f);
        return mat;
    }

    std::shared_ptr<Material> Material::CreateUnlit(const Maths::Vec4& albedo, std::string_view name)
    {
        auto mat = std::make_shared<Material>(name);
        mat->SetAlbedo(albedo);
        mat->SetUnlit(true);
        return mat;
    }
}
