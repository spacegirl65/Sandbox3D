// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "ObjectInspectorPanel.h"
#include "EditorWidgets.h"
#include "Engine/Assets.h"
#include "Engine/Base.h"
#include "Engine/Body.h"
#include "Engine/Camera.h"
#include "Engine/CelestialBody.h"
#include "Engine/Collider.h"
#include "Engine/Light.h"
#include "Engine/LightChannel.h"
#include "Engine/Planetoid.h"
#include "Engine/RigidBody.h"
#include "Engine/Scene.h"
#include "Engine/Star.h"
#include "Maths/PhysicalConstants.h"
#include "Renderer/Material.h"
#include "Renderer/Mesh.h"
#include "Renderer/Texture.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

namespace Sandbox3D::Editor
{
    namespace
    {
        constexpr const char* ObjectInspectorWindowLabel = "      Object Inspector###Object Inspector";

        bool BeginInspectorTable(const char* id)
        {
            if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_None))
            {
                return false;
            }
            const float labelColumnWidth = std::max(140.0f, ImGui::GetFontSize() * 8.0f);
            ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, labelColumnWidth);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            return true;
        }

        std::string FormatLightChannels(uint32_t mask)
        {
            if (mask == Engine::LightChannel::None)
            {
                return "None";
            }
            if ((mask & Engine::LightChannel::All) == Engine::LightChannel::All)
            {
                return "All";
            }

            std::string result;
            for (const Engine::LightChannel::Descriptor& entry : Engine::LightChannel::NamedChannels)
            {
                if ((mask & entry.bit) != 0)
                {
                    if (!result.empty())
                    {
                        result += ", ";
                    }
                    result += entry.name;
                }
            }

            return result.empty() ? "Custom" : result;
        }

        bool DrawLightChannelCombo(const char* id, uint32_t& channels, ImFont* italicFont)
        {
            const std::string preview = FormatLightChannels(channels);
            std::array<SearchableOption, Engine::LightChannel::NamedChannels.size() + 2> options{};
            options[0] = { "None", channels == Engine::LightChannel::None };
            options[1] = { "All", (channels & Engine::LightChannel::All) == Engine::LightChannel::All };
            for (size_t i = 0; i < Engine::LightChannel::NamedChannels.size(); ++i)
            {
                const auto& entry = Engine::LightChannel::NamedChannels[i];
                options[i + 2] = { entry.name, (channels & entry.bit) != 0 };
            }

            const int toggled = DrawSearchableChecklistCombo(id, preview.c_str(), options, 4, italicFont);
            if (toggled < 0)
            {
                return false;
            }

            if (toggled == 0)
            {
                channels = Engine::LightChannel::None;
            }
            else if (toggled == 1)
            {
                channels = Engine::LightChannel::All;
            }
            else
            {
                const uint32_t bit = Engine::LightChannel::NamedChannels[static_cast<size_t>(toggled - 2)].bit;
                channels ^= bit;
            }
            return true;
        }

        void InspectorRow(const char* label)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::TableNextColumn();
        }

        const char* FormatUpTo3Decimals(double value) noexcept
        {
            const double scaled = std::abs(value) * 1000.0;
            if (std::isfinite(scaled) && scaled < 9e15)
            {
                const long long rounded = std::llround(scaled);
                if ((rounded % 10LL) != 0LL)
                {
                    return "%.3f";
                }
            }
            return "%.2f";
        }

        bool DragDoublesFormatted(
            const char* id,
            double* values,
            int count,
            float speed,
            const double* minVal = nullptr,
            const double* maxVal = nullptr)
        {
            bool changed = false;
            ImGui::PushID(id);
            const float innerSpacing = ImGui::GetStyle().ItemInnerSpacing.x;
            const float totalWidth   = ImGui::GetContentRegionAvail().x;
            const float itemWidth    = std::max(1.0f, (totalWidth - innerSpacing * static_cast<float>(count - 1)) / static_cast<float>(count));
            for (int i = 0; i < count; ++i)
            {
                ImGui::PushID(i);
                if (i > 0)
                {
                    ImGui::SameLine(0.0f, innerSpacing);
                }
                ImGui::SetNextItemWidth(i == count - 1 ? std::max(1.0f, ImGui::GetContentRegionAvail().x) : itemWidth);
                changed |= ImGui::DragScalar(
                    "##v",
                    ImGuiDataType_Double,
                    &values[i],
                    speed,
                    minVal,
                    maxVal,
                    FormatUpTo3Decimals(values[i])
                );
                ImGui::PopID();
            }
            ImGui::PopID();
            return changed;
        }

        bool DragFloatsFormatted(
            const char* id,
            float* values,
            int count,
            float speed,
            float minVal,
            float maxVal)
        {
            bool changed = false;
            ImGui::PushID(id);
            const float innerSpacing = ImGui::GetStyle().ItemInnerSpacing.x;
            const float totalWidth   = ImGui::GetContentRegionAvail().x;
            const float itemWidth    = std::max(1.0f, (totalWidth - innerSpacing * static_cast<float>(count - 1)) / static_cast<float>(count));
            for (int i = 0; i < count; ++i)
            {
                ImGui::PushID(i);
                if (i > 0)
                {
                    ImGui::SameLine(0.0f, innerSpacing);
                }
                ImGui::SetNextItemWidth(i == count - 1 ? std::max(1.0f, ImGui::GetContentRegionAvail().x) : itemWidth);
                changed |= ImGui::DragFloat(
                    "##v",
                    &values[i],
                    speed,
                    minVal,
                    maxVal,
                    FormatUpTo3Decimals(static_cast<double>(values[i]))
                );
                ImGui::PopID();
            }
            ImGui::PopID();
            return changed;
        }

        [[nodiscard]] std::string ResolveEntryDisplayPath(const Engine::AssetDirectoryEntry& entry)
        {
            if (entry.isProcedural || entry.diskPath.empty())
            {
                return entry.canonicalPath;
            }

            std::error_code ec;
            const std::filesystem::path cwd = std::filesystem::current_path(ec);
            if (!ec)
            {
                if (entry.canonicalPath.starts_with("shaders/"))
                {
                    const std::filesystem::path rel = std::filesystem::relative(entry.diskPath, cwd / "source" / "Shaders", ec);
                    if (!ec && !rel.empty())
                    {
                        return std::format("shaders/{}", rel.generic_string());
                    }
                }
                else
                {
                    const std::filesystem::path rel = std::filesystem::relative(entry.diskPath, cwd / "resources", ec);
                    if (!ec && !rel.empty())
                    {
                        return rel.generic_string();
                    }
                }
            }
            return entry.canonicalPath;
        }

        [[nodiscard]] const char* ResolveAssetCategoryName(Engine::ArchiveCategory category) noexcept
        {
            switch (category)
            {
            case Engine::ArchiveCategory::Shaders:   return "Shader";
            case Engine::ArchiveCategory::Materials: return "Material";
            case Engine::ArchiveCategory::Meshes:    return "Mesh";
            case Engine::ArchiveCategory::Textures:  return "Texture";
            case Engine::ArchiveCategory::Terrain:   return "Terrain";
            case Engine::ArchiveCategory::Physics:   return "Physics";
            case Engine::ArchiveCategory::Audio:     return "Audio";
            case Engine::ArchiveCategory::Fonts:     return "Font";
            case Engine::ArchiveCategory::Interface: return "Interface";
            case Engine::ArchiveCategory::World:     return "World";
            case Engine::ArchiveCategory::Unknown:
            default:                                 return "File";
            }
        }

        [[nodiscard]] std::string FormatByteSize(uint64_t bytes)
        {
            constexpr double oneKiB = 1024.0;
            constexpr double oneMiB = 1024.0 * 1024.0;
            if (bytes >= static_cast<uint64_t>(oneMiB))
            {
                return std::format("{:.2f} MiB", static_cast<double>(bytes) / oneMiB);
            }
            if (bytes >= static_cast<uint64_t>(oneKiB))
            {
                return std::format("{:.1f} KiB", static_cast<double>(bytes) / oneKiB);
            }
            return std::format("{} B", bytes);
        }

        // Renders a searchable asset combo box + drag-and-drop target for a given ArchiveCategory.
        // Returns true if a new asset selection was chosen (outSelectedId = Invalid when "None" is picked).
        bool DrawAssetSlotPicker(
            const char* id,
            Engine::ArchiveCategory category,
            const char* dragPayloadType,
            Engine::AssetId currentId,
            std::string_view fallbackPreview,
            bool allowNone,
            ImFont* italicFont,
            Engine::AssetId& outSelectedId)
        {
            const auto allEntries = Engine::Assets::GetDirectoryEntries();

            std::vector<const Engine::AssetDirectoryEntry*> matchingEntries;
            std::vector<std::string> optionLabels;
            matchingEntries.reserve(allEntries.size());
            optionLabels.reserve(allEntries.size() + (allowNone ? 1u : 0u));

            if (allowNone)
            {
                optionLabels.emplace_back("None");
            }

            std::string previewLabel;
            for (const auto& entry : allEntries)
            {
                if (entry.category != category)
                {
                    continue;
                }
                matchingEntries.push_back(&entry);
                std::string label = ResolveEntryDisplayPath(entry);
                if (entry.id == currentId)
                {
                    previewLabel = label;
                }
                optionLabels.push_back(std::move(label));
            }

            if (previewLabel.empty())
            {
                if (!fallbackPreview.empty())
                {
                    previewLabel = std::string(fallbackPreview);
                }
                else
                {
                    previewLabel = "None";
                }
            }

            std::vector<SearchableOption> comboOptions;
            comboOptions.reserve(optionLabels.size());
            for (size_t i = 0; i < optionLabels.size(); ++i)
            {
                bool isSelected = false;
                if (allowNone && i == 0)
                {
                    isSelected = !currentId.IsValid();
                }
                else
                {
                    const size_t entryIdx = allowNone ? (i - 1) : i;
                    isSelected = (entryIdx < matchingEntries.size() && matchingEntries[entryIdx]->id == currentId);
                }
                comboOptions.push_back(SearchableOption{ optionLabels[i].c_str(), isSelected });
            }

            constexpr int maxVisiblePickerRows = 6;
            const int picked = DrawSearchableCombo(id, previewLabel.c_str(), comboOptions, maxVisiblePickerRows, italicFont);

            bool changed = false;
            if (picked >= 0)
            {
                if (allowNone && picked == 0)
                {
                    if (currentId.IsValid())
                    {
                        outSelectedId = Engine::AssetId{};
                        changed       = true;
                    }
                }
                else
                {
                    const size_t entryIdx = allowNone ? static_cast<size_t>(picked - 1) : static_cast<size_t>(picked);
                    if (entryIdx < matchingEntries.size() && matchingEntries[entryIdx]->id != currentId)
                    {
                        outSelectedId = matchingEntries[entryIdx]->id;
                        changed       = true;
                    }
                }
            }

            if (dragPayloadType && ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(dragPayloadType))
                {
                    if (payload->DataSize == sizeof(uint64_t))
                    {
                        uint64_t rawDroppedId = 0;
                        std::memcpy(&rawDroppedId, payload->Data, sizeof(rawDroppedId));
                        const Engine::AssetId droppedId(rawDroppedId);
                        if (droppedId.IsValid() && droppedId != currentId)
                        {
                            outSelectedId = droppedId;
                            changed       = true;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }

            return changed;
        }

        struct MaterialEditResult
        {
            bool modifiedContinuous{ false };
            bool modifiedImmediate{ false };
        };

        MaterialEditResult DrawMaterialPropertiesTable(
            const char* tableId,
            Renderer::Material& material,
            ImFont* italicFont)
        {
            MaterialEditResult result{};
            if (!BeginInspectorTable(tableId))
            {
                return result;
            }

            // Surface shader selection
            InspectorRow("Shader");
            const std::string& currentShader = material.GetShaderName();
            const std::array<SearchableOption, 2> shaderOptions =
            {{
                { "StandardPBR", currentShader == "StandardPBR" && !material.IsUnlit() },
                { "Unlit",       material.IsUnlit() }
            }};
            const char* shaderPreview = material.IsUnlit() ? "Unlit" : (currentShader.empty() ? "StandardPBR" : currentShader.c_str());
            const int pickedShader = DrawSearchableCombo("##MatShader", shaderPreview, shaderOptions, 4, italicFont);
            if (pickedShader == 0 && (material.IsUnlit() || currentShader != "StandardPBR"))
            {
                material.SetUnlit(false);
                material.SetShaderName("StandardPBR");
                result.modifiedImmediate = true;
            }
            else if (pickedShader == 1 && !material.IsUnlit())
            {
                material.SetUnlit(true);
                material.SetShaderName("Unlit");
                result.modifiedImmediate = true;
            }

            // Albedo RGBA colour picker
            InspectorRow("Albedo");
            const Maths::Vec4 currentAlbedo = material.GetAlbedo();
            float albedo[4] = { currentAlbedo.x, currentAlbedo.y, currentAlbedo.z, currentAlbedo.w };
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::ColorEdit4("##MatAlbedo", albedo))
            {
                material.SetAlbedo(
                    std::clamp(albedo[0], 0.0f, 1.0f),
                    std::clamp(albedo[1], 0.0f, 1.0f),
                    std::clamp(albedo[2], 0.0f, 1.0f),
                    std::clamp(albedo[3], 0.0f, 1.0f)
                );
                result.modifiedContinuous = true;
            }

            // PBR scalar parameters
            InspectorRow("Roughness");
            float roughness = material.GetRoughness();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::DragFloat("##MatRoughness", &roughness, 0.005f, 0.0f, 1.0f, FormatUpTo3Decimals(roughness)))
            {
                material.SetRoughness(std::clamp(roughness, 0.0f, 1.0f));
                result.modifiedContinuous = true;
            }

            InspectorRow("Metallic");
            float metallic = material.GetMetallic();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::DragFloat("##MatMetallic", &metallic, 0.005f, 0.0f, 1.0f, FormatUpTo3Decimals(metallic)))
            {
                material.SetMetallic(std::clamp(metallic, 0.0f, 1.0f));
                result.modifiedContinuous = true;
            }

            InspectorRow("Specular");
            float specular = material.GetSpecular();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            if (ImGui::DragFloat("##MatSpecular", &specular, 0.005f, 0.0f, 1.0f, FormatUpTo3Decimals(specular)))
            {
                material.SetSpecular(std::clamp(specular, 0.0f, 1.0f));
                result.modifiedContinuous = true;
            }

            InspectorRow("Emissive");
            const Maths::Vec3 currentEmissive = material.GetEmissive();
            float emissive[3] = { currentEmissive.x, currentEmissive.y, currentEmissive.z };
            if (DragFloatsFormatted("##MatEmissive", emissive, 3, 0.02f, 0.0f, 100.0f))
            {
                material.SetEmissive(
                    std::max(0.0f, emissive[0]),
                    std::max(0.0f, emissive[1]),
                    std::max(0.0f, emissive[2])
                );
                result.modifiedContinuous = true;
            }

            InspectorRow("Light Channels");
            uint32_t lightChannels = material.GetLightChannels();
            if (DrawLightChannelCombo("##MatLightChannels", lightChannels, italicFont))
            {
                material.SetLightChannels(lightChannels);
                result.modifiedImmediate = true;
            }

            InspectorRow("Flags");
            {
                bool wireframe   = material.IsWireframe();
                bool transparent = material.IsTransparent();
                bool unlit       = material.IsUnlit();

                if (ImGui::Checkbox("Wireframe##MatFlag", &wireframe))
                {
                    material.SetWireframe(wireframe);
                    result.modifiedImmediate = true;
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Transparent##MatFlag", &transparent))
                {
                    material.SetTransparent(transparent);
                    result.modifiedImmediate = true;
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Unlit##MatFlag", &unlit))
                {
                    material.SetUnlit(unlit);
                    if (!unlit && (material.GetShaderName() == "Unlit" || material.GetShaderName() == "Standard"))
                    {
                        material.SetShaderName("StandardPBR");
                    }
                    result.modifiedImmediate = true;
                }
            }

            // Texture map slots (combo + drag-and-drop targets accepting S3D_ASSET_TEXTURE)
            auto drawTextureSlot = [&](const char* rowLabel,
                                       const char* comboId,
                                       Engine::AssetId currentTexId,
                                       const std::string& currentTexPath,
                                       auto setPathFn,
                                       auto setIdFn,
                                       auto setHandleFn)
            {
                InspectorRow(rowLabel);
                Engine::AssetId pickedTexId{};
                if (DrawAssetSlotPicker(
                        comboId,
                        Engine::ArchiveCategory::Textures,
                        AssetDragPayloadTexture,
                        currentTexId,
                        currentTexPath,
                        /* allowNone = */ true,
                        italicFont,
                        pickedTexId))
                {
                    if (!pickedTexId.IsValid())
                    {
                        setPathFn(std::string_view{});
                        setIdFn(Engine::AssetId{});
                        setHandleFn(Engine::AssetHandle<Renderer::Texture>::Invalid());
                    }
                    else
                    {
                        if (const auto* texEntry = Engine::Assets::FindDirectoryEntry(pickedTexId))
                        {
                            setPathFn(texEntry->canonicalPath);
                        }
                        else
                        {
                            setPathFn(std::string_view{});
                            setIdFn(pickedTexId);
                        }
                        setHandleFn(Engine::Assets::LoadById<Renderer::Texture>(pickedTexId));
                    }
                    result.modifiedImmediate = true;
                }
            };

            drawTextureSlot(
                "Albedo Texture",
                "##MatAlbedoTex",
                material.GetAlbedoTextureId(),
                material.GetAlbedoTexturePath(),
                [&](std::string_view p) { material.SetAlbedoTexturePath(p); },
                [&](Engine::AssetId id) { material.SetAlbedoTextureId(id); },
                [&](Engine::AssetHandle<Renderer::Texture> h) { material.SetAlbedoTexture(h); }
            );

            drawTextureSlot(
                "Normal Texture",
                "##MatNormalTex",
                material.GetNormalTextureId(),
                material.GetNormalTexturePath(),
                [&](std::string_view p) { material.SetNormalTexturePath(p); },
                [&](Engine::AssetId id) { material.SetNormalTextureId(id); },
                [&](Engine::AssetHandle<Renderer::Texture> h) { material.SetNormalTexture(h); }
            );

            drawTextureSlot(
                "Roughness Texture",
                "##MatRoughnessTex",
                material.GetRoughnessTextureId(),
                material.GetRoughnessTexturePath(),
                [&](std::string_view p) { material.SetRoughnessTexturePath(p); },
                [&](Engine::AssetId id) { material.SetRoughnessTextureId(id); },
                [&](Engine::AssetHandle<Renderer::Texture> h) { material.SetRoughnessTexture(h); }
            );

            ImGui::EndTable();
            return result;
        }

        void DrawBodySection(Engine::Body& body, ImFont* italicFont)
        {
            if (!ImGui::CollapsingHeader("Body", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##BodyTable"))
            {
                InspectorRow("Velocity");
                const Maths::Vec3D currentVel = body.GetVelocity();
                double velocity[3] = { currentVel.x, currentVel.y, currentVel.z };
                if (DragDoublesFormatted("##Velocity", velocity, 3, 0.1f))
                {
                    body.SetVelocity(Maths::Vec3D(velocity[0], velocity[1], velocity[2]));
                }

                InspectorRow("Grounded");
                bool grounded = body.IsGrounded();
                if (ImGui::Checkbox("##Grounded", &grounded))
                {
                    body.SetGrounded(grounded);
                }

                InspectorRow("Light Channels");
                uint32_t channels = body.GetLightChannels();
                if (DrawLightChannelCombo("##LightChannels", channels, italicFont))
                {
                    body.SetLightChannels(channels);
                }

                InspectorRow("Mesh");
                if (!Engine::Assets::IsInitialised())
                {
                    ImGui::AlignTextToFramePadding();
                    if (const auto* mesh = body.ResolveMesh())
                    {
                        const char* meshName = mesh->GetName().empty() ? "<Mesh>" : mesh->GetName().c_str();
                        ImGui::TextDisabled("%s", meshName);
                    }
                    else
                    {
                        ImGui::TextDisabled("None");
                    }
                }
                else
                {
                    const Engine::AssetId currentMeshId = body.GetMeshHandle().IsValid()
                        ? Engine::Assets::GetId(body.GetMeshHandle())
                        : Engine::AssetId{};
                    std::string_view fallbackMeshName{};
                    if (const auto* resolvedMesh = body.ResolveMesh(); resolvedMesh && !currentMeshId.IsValid())
                    {
                        fallbackMeshName = resolvedMesh->GetName();
                    }

                    Engine::AssetId selectedMeshId{};
                    if (DrawAssetSlotPicker(
                            "##BodyMeshPicker",
                            Engine::ArchiveCategory::Meshes,
                            AssetDragPayloadMesh,
                            currentMeshId,
                            fallbackMeshName,
                            /* allowNone = */ true,
                            italicFont,
                            selectedMeshId))
                    {
                        if (!selectedMeshId.IsValid())
                        {
                            body.SetMesh(Engine::AssetHandle<Renderer::Mesh>::Invalid());
                        }
                        else
                        {
                            body.SetMesh(Engine::Assets::LoadById<Renderer::Mesh>(selectedMeshId));
                        }
                    }
                }

                InspectorRow("Material");
                if (!Engine::Assets::IsInitialised())
                {
                    ImGui::AlignTextToFramePadding();
                    if (const auto* material = body.ResolveMaterial())
                    {
                        const char* matName = material->GetName().empty() ? "<Material>" : material->GetName().c_str();
                        ImGui::TextDisabled("%s", matName);
                    }
                    else
                    {
                        ImGui::TextDisabled("None");
                    }
                }
                else
                {
                    const Engine::AssetId currentMatId = body.GetMaterialHandle().IsValid()
                        ? Engine::Assets::GetId(body.GetMaterialHandle())
                        : Engine::AssetId{};
                    std::string_view fallbackMatName{};
                    if (const auto* resolvedMat = body.ResolveMaterial(); resolvedMat && !currentMatId.IsValid())
                    {
                        fallbackMatName = resolvedMat->GetName();
                    }

                    Engine::AssetId selectedMatId{};
                    if (DrawAssetSlotPicker(
                            "##BodyMaterialPicker",
                            Engine::ArchiveCategory::Materials,
                            AssetDragPayloadMaterial,
                            currentMatId,
                            fallbackMatName,
                            /* allowNone = */ false,
                            italicFont,
                            selectedMatId))
                    {
                        body.SetMaterial(Engine::Assets::LoadById<Renderer::Material>(selectedMatId));
                    }
                }

                ImGui::EndTable();
            }
        }

        void DrawColliderSection(Engine::Body& body, ImFont* italicFont)
        {
            if (!ImGui::CollapsingHeader("Collider", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##ColliderTable"))
            {
                InspectorRow("Type");
                const std::string_view colliderType = body.GetColliderTypeName();
                const std::string preview(colliderType);
                const std::array<SearchableOption, 4> colliderOptions =
                {{
                    { "None",    !body.HasCollider() },
                    { "Box",     body.IsBoxCollider() },
                    { "Sphere",  body.IsSphereCollider() },
                    { "Capsule", body.IsCapsuleCollider() }
                }};

                const int picked = DrawSearchableCombo("##ColliderType", preview.c_str(), colliderOptions, 4, italicFont);
                if (picked >= 0)
                {
                    const Maths::Vec3D currentOffset = body.HasCollider()
                        ? body.GetCollider()->GetOffset()
                        : Maths::Vec3D{ 0.0, 0.0, 0.0 };

                    if (picked == 0)
                    {
                        body.RemoveCollider();
                    }
                    else if (picked == 1 && !body.IsBoxCollider())
                    {
                        body.SetBoxCollider(Maths::Vec3D{ 0.5, 0.5, 0.5 }, currentOffset);
                    }
                    else if (picked == 2 && !body.IsSphereCollider())
                    {
                        body.SetSphereCollider(0.5, currentOffset);
                    }
                    else if (picked == 3 && !body.IsCapsuleCollider())
                    {
                        body.SetCapsuleCollider(0.35, 0.70, currentOffset);
                    }
                }

                if (const auto collider = body.GetCollider())
                {
                    InspectorRow("Offset");
                    const Maths::Vec3D currentOffset = collider->GetOffset();
                    double offset[3] = { currentOffset.x, currentOffset.y, currentOffset.z };
                    if (DragDoublesFormatted("##ColliderOffset", offset, 3, 0.05f))
                    {
                        collider->SetOffset(Maths::Vec3D(offset[0], offset[1], offset[2]));
                    }

                    if (auto* box = collider->As<Engine::BoxCollider>())
                    {
                        InspectorRow("Half Extents");
                        const Maths::Vec3D currentExtents = box->GetHalfExtents();
                        double extents[3] = { currentExtents.x, currentExtents.y, currentExtents.z };
                        constexpr double minExtent = 0.001;
                        if (DragDoublesFormatted("##BoxHalfExtents", extents, 3, 0.05f, &minExtent))
                        {
                            box->SetHalfExtents(Maths::Vec3D(
                                std::max(minExtent, extents[0]),
                                std::max(minExtent, extents[1]),
                                std::max(minExtent, extents[2])
                            ));
                        }
                    }
                    else if (auto* sphere = collider->As<Engine::SphereCollider>())
                    {
                        InspectorRow("Radius");
                        double radius = sphere->GetRadius();
                        constexpr double minRadius = 0.001;
                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::DragScalar("##SphereRadius", ImGuiDataType_Double, &radius, 0.05f, &minRadius, nullptr, FormatUpTo3Decimals(radius)))
                        {
                            sphere->SetRadius(std::max(minRadius, radius));
                        }
                    }
                    else if (auto* capsule = collider->As<Engine::CapsuleCollider>())
                    {
                        InspectorRow("Radius");
                        double radius = capsule->GetRadius();
                        constexpr double minRadius = 0.001;
                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::DragScalar("##CapsuleRadius", ImGuiDataType_Double, &radius, 0.02f, &minRadius, nullptr, FormatUpTo3Decimals(radius)))
                        {
                            capsule->SetRadius(std::max(minRadius, radius));
                        }

                        InspectorRow("Cylinder Height");
                        double cylHeight = capsule->GetCylinderHeight();
                        constexpr double minHeight = 0.0;
                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::DragScalar("##CapsuleCylHeight", ImGuiDataType_Double, &cylHeight, 0.05f, &minHeight, nullptr, FormatUpTo3Decimals(cylHeight)))
                        {
                            capsule->SetCylinderHeight(std::max(minHeight, cylHeight));
                        }

                        InspectorRow("Total Height");
                        ImGui::AlignTextToFramePadding();
                        const double totalHeight = capsule->GetTotalHeight();
                        ImGui::TextDisabled(FormatUpTo3Decimals(totalHeight), totalHeight);
                    }
                }

                ImGui::EndTable();
            }

            if (const auto* mesh = body.ResolveMesh(); mesh && (body.IsBoxCollider() || body.IsSphereCollider()))
            {
                if (ImGui::Button("Fit To Mesh", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
                {
                    if (body.IsBoxCollider())
                    {
                        body.SetCollider(Engine::BoxCollider::CreateFromMesh(*mesh));
                    }
                    else if (body.IsSphereCollider())
                    {
                        body.SetCollider(Engine::SphereCollider::CreateFromMesh(*mesh));
                    }
                }
            }
        }

        void DrawCameraSection(
            Engine::Camera& camera,
            const std::shared_ptr<Engine::Base>& selected,
            EditorContext& context,
            ImFont* italicFont)
        {
            if (!ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##CameraTable"))
            {
                if (context.scene)
                {
                    InspectorRow("Active Camera");
                    if (context.scene->GetCamera() == &camera)
                    {
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextDisabled("Active");
                    }
                    else if (ImGui::Button("Set Active", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
                    {
                        if (auto cameraPtr = std::dynamic_pointer_cast<Engine::Camera>(selected))
                        {
                            context.scene->SetCamera(std::move(cameraPtr));
                        }
                    }
                }

                InspectorRow("Projection");
                const bool isPerspective = camera.IsPerspective();
                const std::array<SearchableOption, 2> projectionOptions =
                {{
                    { "Perspective",  isPerspective },
                    { "Orthographic", !isPerspective }
                }};
                const int pickedProj = DrawSearchableCombo(
                    "##CameraProjection",
                    isPerspective ? "Perspective" : "Orthographic",
                    projectionOptions,
                    4,
                    italicFont
                );
                if (pickedProj == 0 && !isPerspective)
                {
                    camera.SetPerspective(camera.GetFovY(), camera.GetAspectRatio(), camera.GetNearZ(), camera.GetFarZ());
                }
                else if (pickedProj == 1 && isPerspective)
                {
                    camera.SetOrthographic(camera.GetOrthoWidth(), camera.GetOrthoHeight(), camera.GetNearZ(), camera.GetFarZ());
                }

                if (camera.IsPerspective())
                {
                    InspectorRow("Field of View");
                    float fovDeg = Maths::ToDegrees(camera.GetFovY());
                    const float aspectRatio = camera.GetAspectRatio();
                    char aspectValueBuf[16]{};
                    std::snprintf(aspectValueBuf, sizeof(aspectValueBuf), FormatUpTo3Decimals(static_cast<double>(aspectRatio)), aspectRatio);
                    char aspectBuf[32]{};
                    std::snprintf(aspectBuf, sizeof(aspectBuf), "Aspect: %s", aspectValueBuf);
                    const float spacing     = ImGui::GetStyle().ItemSpacing.x;
                    const float aspectWidth = ImGui::CalcTextSize(aspectBuf).x;
                    const float fovWidth    = std::max(60.0f, ImGui::GetContentRegionAvail().x - aspectWidth - spacing);

                    ImGui::SetNextItemWidth(fovWidth);
                    if (ImGui::DragFloat("##CameraFov", &fovDeg, 0.5f, 1.0f, 179.0f, "%.1f"))
                    {
                        fovDeg = std::clamp(fovDeg, 1.0f, 179.0f);
                        camera.SetPerspective(Maths::ToRadians(fovDeg), camera.GetAspectRatio(), camera.GetNearZ(), camera.GetFarZ());
                    }
                    ImGui::SameLine();
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextDisabled("%s", aspectBuf);
                }
                else
                {
                    InspectorRow("Ortho Size");
                    float orthoSize[2] = { camera.GetOrthoWidth(), camera.GetOrthoHeight() };
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragFloat2("##CameraOrthoSize", orthoSize, 0.1f, 0.01f, 100000.0f, "%.2f"))
                    {
                        const float width  = std::max(0.01f, orthoSize[0]);
                        const float height = std::max(0.01f, orthoSize[1]);
                        camera.SetOrthographic(width, height, camera.GetNearZ(), camera.GetFarZ());
                    }
                }

                auto applyClipPlanes = [&camera](float nearZ, float farZ)
                {
                    if (camera.IsPerspective())
                    {
                        camera.SetPerspective(camera.GetFovY(), camera.GetAspectRatio(), nearZ, farZ);
                    }
                    else
                    {
                        camera.SetOrthographic(camera.GetOrthoWidth(), camera.GetOrthoHeight(), nearZ, farZ);
                    }
                };

                InspectorRow("Near Clip");
                float nearZ = camera.GetNearZ();
                const float maxNear = std::max(0.002f, camera.GetFarZ() - 0.001f);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragFloat("##CameraNear", &nearZ, 0.01f, 0.001f, maxNear, FormatUpTo3Decimals(static_cast<double>(nearZ))))
                {
                    nearZ = std::clamp(nearZ, 0.001f, maxNear);
                    applyClipPlanes(nearZ, camera.GetFarZ());
                }

                InspectorRow("Far Clip");
                float farZ = camera.GetFarZ();
                const float minFar = camera.GetNearZ() + 0.001f;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragFloat("##CameraFar", &farZ, 10.0f, minFar, 1000000.0f, "%.1f"))
                {
                    farZ = std::clamp(farZ, minFar, 1000000.0f);
                    applyClipPlanes(camera.GetNearZ(), farZ);
                }

                ImGui::EndTable();
            }
        }

        void DrawLightSection(Engine::Light& light, ImFont* italicFont)
        {
            if (!ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##LightTable"))
            {
                InspectorRow("Type");
                const Engine::LightType currentType = light.GetLightType();
                const std::string_view typeName = Engine::GetLightTypeName(currentType);
                const std::string preview(typeName);
                const std::array<SearchableOption, 3> typeOptions =
                {{
                    { "Directional", currentType == Engine::LightType::Directional },
                    { "Point",       currentType == Engine::LightType::Point },
                    { "Spot",        currentType == Engine::LightType::Spot }
                }};
                const int pickedType = DrawSearchableCombo("##LightType", preview.c_str(), typeOptions, 4, italicFont);
                if (pickedType == 0)
                {
                    light.SetLightType(Engine::LightType::Directional);
                }
                else if (pickedType == 1)
                {
                    light.SetLightType(Engine::LightType::Point);
                }
                else if (pickedType == 2)
                {
                    light.SetLightType(Engine::LightType::Spot);
                }

                InspectorRow("Light Channels");
                uint32_t channels = light.GetChannels();
                if (DrawLightChannelCombo("##LightChannels", channels, italicFont))
                {
                    light.SetChannels(channels);
                }

                InspectorRow("Colour");
                const Maths::Vec4 currentColour = light.GetColor();
                float colour[3] = { currentColour.x, currentColour.y, currentColour.z };
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::ColorEdit3("##LightColour", colour))
                {
                    light.SetColor(Maths::Vec4(colour[0], colour[1], colour[2], currentColour.w));
                }

                InspectorRow("Temperature");
                float kelvin = light.GetColourTemperature();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragFloat("##LightTemperature", &kelvin, 25.0f, 1000.0f, 40000.0f, "%.0f K"))
                {
                    light.SetColourTemperature(std::clamp(kelvin, 1000.0f, 40000.0f));
                }

                InspectorRow("Intensity");
                float intensity = light.GetIntensity();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragFloat("##LightIntensity", &intensity, 0.05f, 0.0f, 1000.0f, "%.2f"))
                {
                    light.SetIntensity(std::max(0.0f, intensity));
                }

                const Engine::LightType activeType = light.GetLightType();

                if (activeType == Engine::LightType::Point || activeType == Engine::LightType::Spot)
                {
                    InspectorRow("Range");
                    float range = light.GetRange();
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragFloat("##LightRange", &range, 0.5f, 0.01f, 100000.0f, "%.2f"))
                    {
                        light.SetRange(std::max(0.01f, range));
                    }

                    InspectorRow("Attenuation");
                    const Maths::Vec4 currentAtten = light.GetAttenuation();
                    if (activeType == Engine::LightType::Point)
                    {
                        float atten[3] = { currentAtten.x, currentAtten.y, currentAtten.z };
                        if (DragFloatsFormatted("##LightAttenuation", atten, 3, 0.005f, 0.0f, 10.0f))
                        {
                            light.SetAttenuation(
                                std::max(0.0f, atten[0]),
                                std::max(0.0f, atten[1]),
                                std::max(0.0f, atten[2])
                            );
                        }
                    }
                    else
                    {
                        float atten[2] = { currentAtten.x, currentAtten.y };
                        if (DragFloatsFormatted("##LightAttenuation", atten, 2, 0.005f, 0.0f, 10.0f))
                        {
                            light.SetAttenuation(
                                std::max(0.0f, atten[0]),
                                std::max(0.0f, atten[1]),
                                currentAtten.z
                            );
                        }
                    }
                }

                if (activeType == Engine::LightType::Spot)
                {
                    float innerDeg = Maths::ToDegrees(light.GetInnerSpotAngle());
                    float outerDeg = Maths::ToDegrees(light.GetOuterSpotAngle());

                    InspectorRow("Inner Angle");
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragFloat("##LightInnerAngle", &innerDeg, 0.5f, 0.0f, 89.5f, "%.1f deg"))
                    {
                        innerDeg = std::clamp(innerDeg, 0.0f, 89.5f);
                        outerDeg = std::max(outerDeg, innerDeg);
                        light.SetSpotAngles(Maths::ToRadians(innerDeg), Maths::ToRadians(outerDeg));
                    }

                    InspectorRow("Outer Angle");
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragFloat("##LightOuterAngle", &outerDeg, 0.5f, 0.0f, 89.5f, "%.1f deg"))
                    {
                        outerDeg = std::clamp(outerDeg, 0.0f, 89.5f);
                        innerDeg = std::min(innerDeg, outerDeg);
                        light.SetSpotAngles(Maths::ToRadians(innerDeg), Maths::ToRadians(outerDeg));
                    }
                }

                ImGui::EndTable();
            }
        }

        [[nodiscard]] const char* FormatConicTypeName(Maths::ConicType conicType) noexcept
        {
            switch (conicType)
            {
            case Maths::ConicType::Circular:   return "Circular";
            case Maths::ConicType::Elliptical: return "Elliptical";
            case Maths::ConicType::Parabolic:  return "Parabolic";
            case Maths::ConicType::Hyperbolic: return "Hyperbolic";
            default:                           return "Unknown";
            }
        }

        [[nodiscard]] std::string FormatDurationReadable(double seconds)
        {
            if (!std::isfinite(seconds) || seconds <= 0.0)
            {
                return "Unbound";
            }
            if (seconds >= Maths::PhysicalConstants::JulianYearSeconds)
            {
                return std::format("{:.3f} yr", seconds / Maths::PhysicalConstants::JulianYearSeconds);
            }
            if (seconds >= Maths::PhysicalConstants::JulianDaySeconds)
            {
                return std::format("{:.2f} d", seconds / Maths::PhysicalConstants::JulianDaySeconds);
            }
            constexpr double secondsPerHour = 3600.0;
            if (seconds >= secondsPerHour)
            {
                return std::format("{:.2f} h", seconds / secondsPerHour);
            }
            return std::format("{:.2f} s", seconds);
        }

        void DrawOrbitStateSection(Engine::Body& body, EditorContext& context, ImFont* italicFont)
        {
            if (!body.HasOrbitState())
            {
                if (ImGui::Button("Add Orbit State", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
                {
                    Engine::OrbitState initialOrbit{};
                    if (context.scene)
                    {
                        if (const auto star = context.scene->GetStar(); star && star.get() != &body)
                        {
                            initialOrbit.parentBodyId        = star->GetId();
                            initialOrbit.parentBody          = star;
                            initialOrbit.elements.centralMu  = star->GetGravitationalParameter();
                        }
                    }
                    initialOrbit.elements.semiMajorAxis = Maths::PhysicalConstants::AstronomicalUnit;
                    body.SetOrbitState(initialOrbit);
                    if (context.scene)
                    {
                        context.scene->EvaluateBodyOrbit(body, context.scene->GetOrbitalEpoch());
                    }
                }
                return;
            }

            if (!ImGui::CollapsingHeader("Orbit State", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            Engine::OrbitState* orbit = body.GetOrbitStateMutable();
            if (!orbit)
            {
                return;
            }

            bool orbitEdited = false;

            if (BeginInspectorTable("##OrbitStateTable"))
            {
                InspectorRow("Enabled");
                if (ImGui::Checkbox("##OrbitEnabled", &orbit->enabled))
                {
                    orbitEdited = true;
                }

                if (context.scene)
                {
                    InspectorRow("Primary Body");
                    std::vector<std::shared_ptr<Engine::Base>> candidatePrimaries;
                    std::vector<std::string> candidateLabels;
                    candidateLabels.emplace_back("None (Origin)");

                    const auto currentParent = orbit->parentBody.lock();
                    const uint32_t currentParentId = currentParent ? currentParent->GetId() : orbit->parentBodyId;
                    std::string previewLabel = "None (Origin)";

                    for (const auto& obj : context.scene->GetObjects())
                    {
                        if (!obj || obj.get() == &body || dynamic_cast<const Engine::Body*>(obj.get()) == nullptr)
                        {
                            continue;
                        }
                        candidatePrimaries.push_back(obj);
                        std::string label = obj->GetName().empty() ? std::format("Object {}", obj->GetId()) : obj->GetName();
                        if (obj->GetId() == currentParentId)
                        {
                            previewLabel = label;
                        }
                        candidateLabels.push_back(std::move(label));
                    }

                    std::vector<SearchableOption> primaryOptions;
                    primaryOptions.reserve(candidateLabels.size());
                    primaryOptions.push_back({ candidateLabels[0].c_str(), currentParentId == 0u });
                    for (size_t i = 0; i < candidatePrimaries.size(); ++i)
                    {
                        primaryOptions.push_back({
                            candidateLabels[i + 1].c_str(),
                            candidatePrimaries[i]->GetId() == currentParentId
                        });
                    }

                    const int pickedPrimary = DrawSearchableCombo("##OrbitPrimary", previewLabel.c_str(), primaryOptions, 6, italicFont);
                    if (pickedPrimary == 0 && currentParentId != 0u)
                    {
                        orbit->parentBodyId = 0u;
                        orbit->parentBody.reset();
                        orbitEdited = true;
                    }
                    else if (pickedPrimary > 0)
                    {
                        const auto& chosen = candidatePrimaries[static_cast<size_t>(pickedPrimary - 1)];
                        if (chosen->GetId() != currentParentId)
                        {
                            orbit->parentBodyId = chosen->GetId();
                            orbit->parentBody   = chosen;
                            if (const auto* celestial = dynamic_cast<const Engine::CelestialBody*>(chosen.get()))
                            {
                                orbit->elements.centralMu = celestial->GetGravitationalParameter();
                            }
                            orbitEdited = true;
                        }
                    }
                }

                InspectorRow("Central GM");
                double centralMu = orbit->elements.centralMu;
                constexpr double minMu = 0.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitCentralMu", ImGuiDataType_Double, &centralMu, 1.0e9f, &minMu, nullptr, "%.4e m^3/s^2"))
                {
                    orbit->elements.centralMu = std::max(0.0, centralMu);
                    orbitEdited = true;
                }

                InspectorRow("Semi-Major (AU)");
                double semiMajorAu = Maths::PhysicalConstants::MetresToAu(orbit->elements.semiMajorAxis);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitSemiMajorAu", ImGuiDataType_Double, &semiMajorAu, 0.01f, nullptr, nullptr, "%.6f AU"))
                {
                    orbit->elements.semiMajorAxis = Maths::PhysicalConstants::AuToMetres(semiMajorAu);
                    orbitEdited = true;
                }

                InspectorRow("Semi-Major (m)");
                double semiMajorM = orbit->elements.semiMajorAxis;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitSemiMajorM", ImGuiDataType_Double, &semiMajorM, 1000.0f, nullptr, nullptr, "%.1f m"))
                {
                    orbit->elements.semiMajorAxis = semiMajorM;
                    orbitEdited = true;
                }

                InspectorRow("Eccentricity");
                double eccentricity = orbit->elements.eccentricity;
                constexpr double minEcc = 0.0;
                constexpr double maxEcc = 10.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitEcc", ImGuiDataType_Double, &eccentricity, 0.001f, &minEcc, &maxEcc, "%.5f"))
                {
                    orbit->elements.eccentricity = std::max(0.0, eccentricity);
                    orbitEdited = true;
                }

                InspectorRow("Inclination");
                double inclDeg = Maths::ToDegrees(orbit->elements.inclination);
                constexpr double minInclDeg = 0.0;
                constexpr double maxInclDeg = 180.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitIncl", ImGuiDataType_Double, &inclDeg, 0.1f, &minInclDeg, &maxInclDeg, "%.3f deg"))
                {
                    orbit->elements.inclination = Maths::ToRadians(std::clamp(inclDeg, minInclDeg, maxInclDeg));
                    orbitEdited = true;
                }

                InspectorRow("Ascending Node");
                double ascNodeDeg = Maths::ToDegrees(orbit->elements.longitudeOfAscendingNode);
                constexpr double minAngleDeg = 0.0;
                constexpr double maxAngleDeg = 360.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitOmega", ImGuiDataType_Double, &ascNodeDeg, 0.25f, &minAngleDeg, &maxAngleDeg, "%.3f deg"))
                {
                    orbit->elements.longitudeOfAscendingNode = Maths::ToRadians(ascNodeDeg);
                    orbitEdited = true;
                }

                InspectorRow("Arg. Periapsis");
                double argPeriDeg = Maths::ToDegrees(orbit->elements.argumentOfPeriapsis);
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitArgPeri", ImGuiDataType_Double, &argPeriDeg, 0.25f, &minAngleDeg, &maxAngleDeg, "%.3f deg"))
                {
                    orbit->elements.argumentOfPeriapsis = Maths::ToRadians(argPeriDeg);
                    orbitEdited = true;
                }

                InspectorRow("Periapsis Epoch");
                double periEpoch = orbit->elements.periapsisEpoch;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##OrbitPeriEpoch", ImGuiDataType_Double, &periEpoch, 60.0f, nullptr, nullptr, "%.1f s"))
                {
                    orbit->elements.periapsisEpoch = periEpoch;
                    orbitEdited = true;
                }

                InspectorRow("Regime / Period");
                ImGui::AlignTextToFramePadding();
                const std::string periodText = FormatDurationReadable(orbit->elements.GetOrbitalPeriod());
                ImGui::TextDisabled("%s  |  %s", FormatConicTypeName(orbit->elements.GetConicType()), periodText.c_str());

                ImGui::EndTable();
            }

            if (orbitEdited)
            {
                orbit->elementsDirty = true;
                orbit->stateDirty    = true;
                if (context.scene && orbit->enabled)
                {
                    context.scene->EvaluateBodyOrbit(body, context.scene->GetOrbitalEpoch());
                }
            }

            if (ImGui::Button("Remove Orbit State", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
            {
                body.ClearOrbitState();
            }
        }

        void DrawRigidBodySection(Engine::RigidBody& rigidBody)
        {
            if (!ImGui::CollapsingHeader("Rigid Body", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##RigidBodyTable"))
            {
                InspectorRow("Mass (kg)");
                double mass = rigidBody.GetMass();
                constexpr double minMass = 0.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##RbMass", ImGuiDataType_Double, &mass, 1.0f, &minMass, nullptr, FormatUpTo3Decimals(mass)))
                {
                    rigidBody.SetMass(std::max(0.0, mass));
                }

                InspectorRow("Simulation");
                bool isKinematic  = rigidBody.IsKinematic();
                bool lockRotation = rigidBody.IsRotationLocked();
                bool autoInertia  = rigidBody.IsAutoComputeInertiaEnabled();
                if (ImGui::Checkbox("Kinematic##Rb", &isKinematic))
                {
                    rigidBody.SetKinematic(isKinematic);
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Lock Rot##Rb", &lockRotation))
                {
                    rigidBody.SetLockRotation(lockRotation);
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Auto I##Rb", &autoInertia))
                {
                    rigidBody.SetAutoComputeInertia(autoInertia);
                }

                InspectorRow("Centre of Mass");
                const Maths::Vec3D currentCom = rigidBody.GetCenterOfMassOffset();
                double com[3] = { currentCom.x, currentCom.y, currentCom.z };
                if (DragDoublesFormatted("##RbCom", com, 3, 0.02f))
                {
                    rigidBody.SetCenterOfMassOffset(Maths::Vec3D(com[0], com[1], com[2]));
                }

                InspectorRow("Angular Vel");
                const Maths::Vec3D currentAngVel = rigidBody.GetAngularVelocity();
                double angVel[3] = { currentAngVel.x, currentAngVel.y, currentAngVel.z };
                if (DragDoublesFormatted("##RbAngVel", angVel, 3, 0.05f))
                {
                    rigidBody.SetAngularVelocity(Maths::Vec3D(angVel[0], angVel[1], angVel[2]));
                }

                InspectorRow("Damping (Lin/Ang)");
                double damping[2] = { rigidBody.GetLinearDamping(), rigidBody.GetAngularDamping() };
                constexpr double minDamping = 0.0;
                if (DragDoublesFormatted("##RbDamping", damping, 2, 0.01f, &minDamping))
                {
                    rigidBody.SetLinearDamping(damping[0]);
                    rigidBody.SetAngularDamping(damping[1]);
                }

                InspectorRow("Local Frame");
                bool useLocalFrame    = rigidBody.UsesLocalReferenceFrame();
                bool inertialForces   = rigidBody.AppliesInertialFrameForces();
                if (ImGui::Checkbox("Parent Relative##Rb", &useLocalFrame))
                {
                    rigidBody.SetUseLocalReferenceFrame(useLocalFrame);
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Coriolis/Centrifugal##Rb", &inertialForces))
                {
                    rigidBody.SetApplyInertialFrameForces(inertialForces);
                }

                if (rigidBody.IsOperatingInLocalFrame())
                {
                    InspectorRow("Local Lin. Vel");
                    const Maths::Vec3D localLin = rigidBody.GetLocalLinearVelocity();
                    double lVel[3] = { localLin.x, localLin.y, localLin.z };
                    if (DragDoublesFormatted("##RbLocalLinVel", lVel, 3, 0.1f))
                    {
                        rigidBody.SetLocalLinearVelocity(Maths::Vec3D(lVel[0], lVel[1], lVel[2]));
                    }

                    InspectorRow("Local Ang. Vel");
                    const Maths::Vec3D localAng = rigidBody.GetLocalAngularVelocity();
                    double lAng[3] = { localAng.x, localAng.y, localAng.z };
                    if (DragDoublesFormatted("##RbLocalAngVel", lAng, 3, 0.05f))
                    {
                        rigidBody.SetLocalAngularVelocity(Maths::Vec3D(lAng[0], lAng[1], lAng[2]));
                    }
                }

                ImGui::EndTable();
            }
        }

        void DrawCelestialBodySection(Engine::CelestialBody& celestial)
        {
            if (!ImGui::CollapsingHeader("Celestial Body", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##CelestialBodyTable"))
            {
                InspectorRow("Std. GM");
                double mu = celestial.GetGravitationalParameter();
                constexpr double minMu = 0.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbMu", ImGuiDataType_Double, &mu, 1.0e8f, &minMu, nullptr, "%.5e m^3/s^2"))
                {
                    celestial.SetGravitationalParameter(std::max(0.0, mu));
                }

                InspectorRow("Mass (kg)");
                double mass = celestial.GetMass();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbMass", ImGuiDataType_Double, &mass, 1.0e18f, &minMu, nullptr, "%.5e kg"))
                {
                    celestial.SetMass(std::max(0.0, mass));
                }

                InspectorRow("Mean Radius");
                double meanRadius = celestial.GetMeanRadius();
                constexpr double minRadius = Engine::CelestialBody::MinPositiveRadiusMetres;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbMeanRadius", ImGuiDataType_Double, &meanRadius, 1000.0f, &minRadius, nullptr, "%.1f m"))
                {
                    celestial.SetMeanRadius(std::max(minRadius, meanRadius));
                }

                InspectorRow("Surface g / v_esc");
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled(
                    "%.3f m/s^2  |  %.1f m/s",
                    celestial.GetSurfaceGravity(),
                    celestial.GetSurfaceEscapeSpeed()
                );

                InspectorRow("Axial Tilt");
                double tiltDeg = Maths::ToDegrees(celestial.GetAxialTilt());
                constexpr double minTilt = -180.0;
                constexpr double maxTilt = 180.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbAxialTilt", ImGuiDataType_Double, &tiltDeg, 0.1f, &minTilt, &maxTilt, "%.3f deg"))
                {
                    celestial.SetAxialTilt(Maths::ToRadians(tiltDeg));
                }

                InspectorRow("Sidereal Period");
                double periodSec = celestial.GetSiderealRotationPeriod();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbSiderealPeriod", ImGuiDataType_Double, &periodSec, 60.0f, nullptr, nullptr, "%.2f s"))
                {
                    celestial.SetSiderealRotationPeriod(periodSec);
                }

                InspectorRow("Spin Phase");
                double phaseDeg = Maths::ToDegrees(celestial.GetRotationPhase());
                bool spinEnabled = celestial.IsAxialRotationEnabled();
                if (ImGui::Checkbox("##CbSpinEnabled", &spinEnabled))
                {
                    celestial.SetAxialRotationEnabled(spinEnabled);
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##CbPhaseDeg", ImGuiDataType_Double, &phaseDeg, 0.5f, nullptr, nullptr, "%.2f deg"))
                {
                    celestial.SetRotationPhase(Maths::ToRadians(phaseDeg));
                }

                InspectorRow("Laplace SOI");
                bool overrideSoi = celestial.HasSphereOfInfluenceOverride();
                if (ImGui::Checkbox("Override##CbSoi", &overrideSoi))
                {
                    if (overrideSoi)
                    {
                        const double currentSoi = celestial.GetSphereOfInfluenceRadius();
                        celestial.SetSphereOfInfluenceRadius(std::isfinite(currentSoi) && currentSoi > 0.0 ? currentSoi : 1.0e8);
                    }
                    else
                    {
                        celestial.ClearSphereOfInfluenceOverride();
                    }
                }
                ImGui::SameLine();
                if (celestial.HasSphereOfInfluenceOverride())
                {
                    double soiOverride = celestial.GetSphereOfInfluenceOverride();
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragScalar("##CbSoiOverride", ImGuiDataType_Double, &soiOverride, 10000.0f, &minRadius, nullptr, "%.1f m"))
                    {
                        celestial.SetSphereOfInfluenceRadius(std::max(minRadius, soiOverride));
                    }
                }
                else
                {
                    ImGui::AlignTextToFramePadding();
                    const double soiMetres = celestial.GetSphereOfInfluenceRadius();
                    if (!std::isfinite(soiMetres))
                    {
                        ImGui::TextDisabled("Unbounded (Primary)");
                    }
                    else
                    {
                        ImGui::TextDisabled("%.1f km", soiMetres * 1e-3);
                    }
                }

                ImGui::EndTable();
            }
        }

        void DrawStarSection(Engine::Star& star, EditorContext& context, ImFont* italicFont)
        {
            if (!ImGui::CollapsingHeader("Star", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##StarTable"))
            {
                InspectorRow("Luminosity (L_sun)");
                double solarLum = star.GetLuminosityInSolarUnits();
                constexpr double minLum = 0.0;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##StarLumSolar", ImGuiDataType_Double, &solarLum, 0.01f, &minLum, nullptr, "%.4f L_sun"))
                {
                    star.SetLuminosityInSolarUnits(std::max(0.0, solarLum));
                }

                InspectorRow("Luminosity (W)");
                double lumWatts = star.GetLuminosity();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##StarLumWatts", ImGuiDataType_Double, &lumWatts, 1.0e24f, &minLum, nullptr, "%.4e W"))
                {
                    star.SetLuminosity(std::max(0.0, lumWatts));
                }

                InspectorRow("Effective Temp");
                double tempK = star.GetEffectiveTemperature();
                constexpr double minTemp = Engine::Star::MinEffectiveTemperatureKelvin;
                constexpr double maxTemp = Engine::Star::MaxEffectiveTemperatureKelvin;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::DragScalar("##StarTempK", ImGuiDataType_Double, &tempK, 25.0f, &minTemp, &maxTemp, "%.0f K"))
                {
                    star.SetEffectiveTemperature(std::clamp(tempK, minTemp, maxTemp));
                }

                InspectorRow("Chromaticity");
                const Maths::Vec4& chrom = star.GetChromaticityColour();
                ImGui::ColorButton("##StarChromaticitySwatch", ImVec4(chrom.x, chrom.y, chrom.z, 1.0f), ImGuiColorEditFlags_NoTooltip);
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled(
                    "Peak: %.0f nm  |  1 AU: %.1f W/m^2",
                    star.GetPeakWavelengthMetres() * 1.0e9,
                    star.EvaluateIrradianceAtDistance(Maths::PhysicalConstants::AstronomicalUnit)
                );

                if (context.scene)
                {
                    InspectorRow("Scene Sun Light");
                    const auto currentSun = star.GetSunLight();
                    std::vector<std::shared_ptr<Engine::Light>> lights;
                    std::vector<std::string> lightLabels;
                    lightLabels.emplace_back("None");
                    std::string preview = "None";

                    for (const auto& l : context.scene->GetLights())
                    {
                        if (!l)
                        {
                            continue;
                        }
                        lights.push_back(l);
                        std::string label = l->GetName().empty() ? std::format("Light {}", l->GetId()) : l->GetName();
                        if (currentSun && l->GetId() == currentSun->GetId())
                        {
                            preview = label;
                        }
                        lightLabels.push_back(std::move(label));
                    }

                    std::vector<SearchableOption> lightOptions;
                    lightOptions.reserve(lightLabels.size());
                    lightOptions.push_back({ lightLabels[0].c_str(), currentSun == nullptr });
                    for (size_t i = 0; i < lights.size(); ++i)
                    {
                        lightOptions.push_back({
                            lightLabels[i + 1].c_str(),
                            currentSun != nullptr && lights[i]->GetId() == currentSun->GetId()
                        });
                    }

                    const int pickedLight = DrawSearchableCombo("##StarSunLight", preview.c_str(), lightOptions, 5, italicFont);
                    if (pickedLight == 0 && currentSun != nullptr)
                    {
                        star.SetSunLight(nullptr);
                    }
                    else if (pickedLight > 0)
                    {
                        star.SetSunLight(lights[static_cast<size_t>(pickedLight - 1)]);
                    }
                }

                ImGui::EndTable();
            }

            if (ImGui::Button("Derive Luminosity from R & T_eff", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
            {
                star.RecomputeLuminosityFromStefanBoltzmann();
            }
        }

        void DrawPlanetoidSection(Engine::Planetoid& planetoid)
        {
            if (!ImGui::CollapsingHeader("Planetoid", ImGuiTreeNodeFlags_DefaultOpen))
            {
                return;
            }

            if (BeginInspectorTable("##PlanetoidTable"))
            {
                InspectorRow("Triaxial Radii");
                const Maths::Vec3D currentRadii = planetoid.GetTriaxialRadii();
                double radii[3] = { currentRadii.x, currentRadii.y, currentRadii.z };
                constexpr double minR = Engine::CelestialBody::MinPositiveRadiusMetres;
                if (DragDoublesFormatted("##PlanetoidRadii", radii, 3, 500.0f, &minR))
                {
                    planetoid.SetTriaxialRadii(Maths::Vec3D(radii[0], radii[1], radii[2]));
                }

                InspectorRow("Polar Flattening");
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%.5f", planetoid.GetPolarFlattening());

                InspectorRow("Surface Seed");
                uint64_t seed = planetoid.GetSurfaceSeed();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::InputScalar("##PlanetoidSeed", ImGuiDataType_U64, &seed, nullptr, nullptr, "%016llX", ImGuiInputTextFlags_CharsHexadecimal))
                {
                    planetoid.SetSurfaceSeed(seed);
                }

                InspectorRow("Albedo (Geom/Bond)");
                double albedos[2] = { planetoid.GetGeometricAlbedo(), planetoid.GetBondAlbedo() };
                constexpr double minAlb = 0.0;
                constexpr double maxAlb = 1.0;
                if (DragDoublesFormatted("##PlanetoidAlbedos", albedos, 2, 0.005f, &minAlb, &maxAlb))
                {
                    planetoid.SetGeometricAlbedo(albedos[0]);
                    planetoid.SetBondAlbedo(albedos[1]);
                }

                InspectorRow("Surface Tint");
                const Maths::Vec3 currentTint = planetoid.GetSurfaceTintColour();
                float tint[3] = { currentTint.x, currentTint.y, currentTint.z };
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::ColorEdit3("##PlanetoidTint", tint))
                {
                    planetoid.SetSurfaceTintColour(Maths::Vec3(tint[0], tint[1], tint[2]));
                }

                InspectorRow("Atmosphere");
                bool hasAtmosphere = planetoid.HasAtmosphere();
                if (ImGui::Checkbox("Enabled##PlanetoidAtmo", &hasAtmosphere))
                {
                    if (hasAtmosphere)
                    {
                        Engine::AtmosphereParameters defaultAtmo{};
                        defaultAtmo.planetParams.x = static_cast<float>(planetoid.GetMeanRadius());
                        defaultAtmo.planetParams.y = static_cast<float>(planetoid.GetMeanRadius() + 60000.0);
                        planetoid.SetAtmosphere(defaultAtmo);
                    }
                    else
                    {
                        planetoid.ClearAtmosphere();
                    }
                }

                if (Engine::AtmosphereParameters* atmo = planetoid.GetAtmosphereMutable())
                {
                    InspectorRow("Top Radius (m)");
                    float topRadius = atmo->planetParams.y;
                    const float minTop = static_cast<float>(planetoid.GetMeanRadius());
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    if (ImGui::DragFloat("##AtmoTopRadius", &topRadius, 500.0f, minTop, 1.0e9f, "%.1f m"))
                    {
                        atmo->planetParams.y = std::max(minTop, topRadius);
                    }

                    InspectorRow("Rayleigh Scale H");
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                    ImGui::DragFloat("##AtmoRayleighH", &atmo->rayleighParams.w, 50.0f, 1.0f, 500000.0f, "%.1f m");

                    InspectorRow("Mie Scale H / g");
                    float mieHg[2] = { atmo->mieParams.w, atmo->ozoneParams.w };
                    if (DragFloatsFormatted("##AtmoMieHg", mieHg, 2, 0.01f, -0.99f, 500000.0f))
                    {
                        atmo->mieParams.w   = std::max(1.0f, mieHg[0]);
                        atmo->ozoneParams.w = std::clamp(mieHg[1], -0.99f, 0.99f);
                    }
                }

                ImGui::EndTable();
            }
        }
    }

    void ObjectInspectorPanel::FlushDirtyMaterial(Engine::AssetHandle<Renderer::Material> activeHandle)
    {
        if (!m_dirtyMaterialHandle.IsValid())
        {
            return;
        }

        // Flush immediately if the user switched away from the dirty material, or once active widget editing ends
        if (m_dirtyMaterialHandle != activeHandle || !ImGui::IsAnyItemActive())
        {
            (void)Engine::Assets::SaveMaterial(m_dirtyMaterialHandle);
            m_dirtyMaterialHandle = Engine::AssetHandle<Renderer::Material>::Invalid();
        }
    }

    void ObjectInspectorPanel::Draw(EditorContext& context, bool& isOpen, ImFont* italicFont)
    {
        if (ImGui::Begin(ObjectInspectorWindowLabel, &isOpen))
        {
            std::shared_ptr<Engine::Base> selected;
            if (context.scene && context.selectedObjectId != 0)
            {
                selected = context.scene->FindObject(context.selectedObjectId);
            }

            const Engine::AssetDirectoryEntry* selectedAsset = (!selected && context.selectedAssetId.IsValid() && Engine::Assets::IsInitialised())
                ? Engine::Assets::FindDirectoryEntry(context.selectedAssetId)
                : nullptr;

            Engine::AssetHandle<Renderer::Material> inspectedMaterialHandle{};

            if (!selected && !selectedAsset)
            {
                FlushDirtyMaterial();
                ImGui::TextDisabled("Select an object to inspect its properties.");
            }
            else if (selectedAsset)
            {
                const ImGuiStyle& style = ImGui::GetStyle();
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, 2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, 5.0f));
                ImGui::PushID(static_cast<int>(selectedAsset->id.Value() & 0x7FFFFFFFull));

                const float iconSize   = ImGui::GetFontSize() * 0.85f;
                const float rowHeight  = ImGui::GetFrameHeight();
                const ImVec2 cursorPos = ImGui::GetCursorScreenPos();
                const ImVec2 iconCenter(cursorPos.x + iconSize * 0.5f, cursorPos.y + rowHeight * 0.5f);
                DrawAssetItemIcon(
                    ImGui::GetWindowDrawList(),
                    ResolveAssetItemIcon(selectedAsset->category),
                    iconCenter,
                    iconSize,
                    PanelIconColour
                );
                ImGui::Dummy(ImVec2(iconSize, rowHeight));
                ImGui::SameLine();

                const std::string displayPath = ResolveEntryDisplayPath(*selectedAsset);

                if (selectedAsset->category == Engine::ArchiveCategory::Materials)
                {
                    inspectedMaterialHandle = Engine::Assets::Load<Renderer::Material>(selectedAsset->canonicalPath);
                    FlushDirtyMaterial(inspectedMaterialHandle);

                    if (Renderer::Material* material = Engine::Assets::TryGet(inspectedMaterialHandle))
                    {
                        std::array<char, 128> matNameBuffer{};
                        const std::string& currentMatName = material->GetName();
                        const size_t copyLen = std::min(currentMatName.size(), matNameBuffer.size() - 1);
                        std::memcpy(matNameBuffer.data(), currentMatName.data(), copyLen);

                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::InputText("##MaterialAssetName", matNameBuffer.data(), matNameBuffer.size()) && matNameBuffer[0] != '\0')
                        {
                            material->SetName(matNameBuffer.data());
                            m_dirtyMaterialHandle = inspectedMaterialHandle;
                        }

                        ImGui::TextDisabled("Type: Material  |  %s", displayPath.c_str());
                        ImGui::Separator();

                        if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
                        {
                            const MaterialEditResult edit = DrawMaterialPropertiesTable("##AssetMaterialTable", *material, italicFont);
                            if (edit.modifiedImmediate)
                            {
                                (void)Engine::Assets::SaveMaterial(inspectedMaterialHandle);
                                if (m_dirtyMaterialHandle == inspectedMaterialHandle)
                                {
                                    m_dirtyMaterialHandle = Engine::AssetHandle<Renderer::Material>::Invalid();
                                }
                            }
                            else if (edit.modifiedContinuous)
                            {
                                m_dirtyMaterialHandle = inspectedMaterialHandle;
                            }
                        }
                    }
                }
                else
                {
                    FlushDirtyMaterial();

                    const std::string headerTitle = !selectedAsset->diskPath.empty()
                        ? selectedAsset->diskPath.filename().string()
                        : displayPath;
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(headerTitle.c_str());

                    const char* categoryName = ResolveAssetCategoryName(selectedAsset->category);
                    if (selectedAsset->isProcedural)
                    {
                        ImGui::TextDisabled("Type: %s  |  %s", categoryName, displayPath.c_str());
                    }
                    else
                    {
                        const std::string formattedSize = FormatByteSize(selectedAsset->byteSize);
                        ImGui::TextDisabled("Type: %s  |  %s  |  %s", categoryName, formattedSize.c_str(), displayPath.c_str());
                    }
                    ImGui::Separator();

                    if (selectedAsset->category == Engine::ArchiveCategory::Meshes)
                    {
                        if (ImGui::CollapsingHeader("Mesh", ImGuiTreeNodeFlags_DefaultOpen))
                        {
                            auto meshHandle = Engine::Assets::FindLoaded<Renderer::Mesh>(selectedAsset->id);
                            if (!meshHandle.IsValid())
                            {
                                if (ImGui::Button("Load Mesh Info", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
                                {
                                    meshHandle = Engine::Assets::Load<Renderer::Mesh>(selectedAsset->canonicalPath);
                                }
                            }

                            if (const Renderer::Mesh* mesh = Engine::Assets::TryGet(meshHandle))
                            {
                                if (BeginInspectorTable("##AssetMeshStatsTable"))
                                {
                                    InspectorRow("Vertices");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%zu", mesh->GetVertexCount());

                                    InspectorRow("Triangles");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%zu", mesh->GetTriangleCount());

                                    InspectorRow("Clusters");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%zu", mesh->GetClusters().size());

                                    const Maths::Vec3 extents = mesh->GetBoundingBox().GetSize();
                                    InspectorRow("Dimensions");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%.2f x %.2f x %.2f m", extents.x, extents.y, extents.z);

                                    ImGui::EndTable();
                                }
                            }
                        }
                    }
                    else if (selectedAsset->category == Engine::ArchiveCategory::Textures)
                    {
                        if (ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen))
                        {
                            const auto texHandle = Engine::Assets::FindLoaded<Renderer::Texture>(selectedAsset->id);
                            if (const Renderer::Texture* tex = Engine::Assets::TryGet(texHandle))
                            {
                                if (BeginInspectorTable("##AssetTextureStatsTable"))
                                {
                                    InspectorRow("Resolution");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%u x %u", tex->GetWidth(), tex->GetHeight());

                                    InspectorRow("Mip Levels");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%u", static_cast<unsigned int>(tex->GetMipLevels()));

                                    InspectorRow("Dimension");
                                    ImGui::AlignTextToFramePadding();
                                    ImGui::TextDisabled("%s", tex->IsCubemap() ? "Cube Map" : "2D Texture");

                                    ImGui::EndTable();
                                }
                            }
                            else
                            {
                                ImGui::TextDisabled("Asset not currently loaded.");
                            }
                        }
                    }
                }

                FlushDirtyMaterial(inspectedMaterialHandle);
                ImGui::PopID();
                ImGui::PopStyleVar(2);
            }
            else
            {
                const ImGuiStyle& style = ImGui::GetStyle();
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, 2.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, 5.0f));
                ImGui::PushID(static_cast<int>(selected->GetId()));

                // Header: class icon + full-width editable name
                const float iconSize   = ImGui::GetFontSize() * 0.85f;
                const float rowHeight  = ImGui::GetFrameHeight();
                const ImVec2 cursorPos = ImGui::GetCursorScreenPos();
                const ImVec2 iconCenter(cursorPos.x + iconSize * 0.5f, cursorPos.y + rowHeight * 0.5f);
                DrawSceneObjectIcon(
                    ImGui::GetWindowDrawList(),
                    ResolveSceneObjectIcon(*selected),
                    iconCenter,
                    iconSize,
                    PanelIconColour
                );
                ImGui::Dummy(ImVec2(iconSize, rowHeight));
                ImGui::SameLine();

                std::array<char, 128> nameBuffer{};
                const std::string& currentName = selected->GetName();
                const size_t copyLen = std::min(currentName.size(), nameBuffer.size() - 1);
                std::memcpy(nameBuffer.data(), currentName.data(), copyLen);

                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                if (ImGui::InputText("##InspectorName", nameBuffer.data(), nameBuffer.size()) && nameBuffer[0] != '\0')
                {
                    selected->SetName(nameBuffer.data());
                }

                // Read-only ID, Type, and optional Parent metadata
                const std::string_view typeName = selected->GetTypeName();
                ImGui::TextDisabled("ID: %u  |  Type: %.*s", selected->GetId(), static_cast<int>(typeName.size()), typeName.data());
                if (const auto parent = selected->GetParent())
                {
                    const char* parentName = parent->GetName().empty() ? "<Unnamed>" : parent->GetName().c_str();
                    ImGui::TextDisabled("Parent: %s", parentName);
                }

                // Active / Visible toggles
                bool isActive  = selected->IsActive();
                bool isVisible = selected->IsVisible();
                if (ImGui::Checkbox("Active", &isActive))
                {
                    selected->SetActive(isActive);
                }
                ImGui::SameLine();
                if (ImGui::Checkbox("Visible", &isVisible))
                {
                    selected->SetVisible(isVisible);
                }

                ImGui::Separator();

                // Transform section (64-bit world matrix: position, Euler rotation, and scale)
                if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    if (BeginInspectorTable("##TransformTable"))
                    {
                        const Maths::Mat4x4D& worldMatrix = selected->GetWorldMatrix();
                        const Maths::Vec3D currentPos = selected->GetPosition();
                        const Maths::Vec3D currentEulerRad = worldMatrix.GetEulerAngles();
                        const Maths::Vec3D currentScale(
                            Maths::Vec3D(worldMatrix.m[0][0], worldMatrix.m[0][1], worldMatrix.m[0][2]).Length(),
                            Maths::Vec3D(worldMatrix.m[1][0], worldMatrix.m[1][1], worldMatrix.m[1][2]).Length(),
                            Maths::Vec3D(worldMatrix.m[2][0], worldMatrix.m[2][1], worldMatrix.m[2][2]).Length()
                        );

                        InspectorRow("Position");
                        double position[3] = { currentPos.x, currentPos.y, currentPos.z };
                        if (DragDoublesFormatted("##Position", position, 3, 0.1f))
                        {
                            selected->SetPosition(Maths::Vec3D(position[0], position[1], position[2]));
                        }

                        InspectorRow("Rotation");
                        double rotationDeg[3] = {
                            Maths::ToDegrees(currentEulerRad.x),
                            Maths::ToDegrees(currentEulerRad.y),
                            Maths::ToDegrees(currentEulerRad.z)
                        };
                        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
                        if (ImGui::DragScalarN("##Rotation", ImGuiDataType_Double, rotationDeg, 3, 0.5f, nullptr, nullptr, "%.2f"))
                        {
                            const Maths::Vec3D safeScale(
                                std::max(0.001, currentScale.x),
                                std::max(0.001, currentScale.y),
                                std::max(0.001, currentScale.z)
                            );
                            Maths::Mat4x4D updated = Maths::Mat4x4D::Scale(safeScale)
                                * Maths::Mat4x4D::RotationYawPitchRoll(
                                    Maths::ToRadians(rotationDeg[1]),
                                    Maths::ToRadians(rotationDeg[0]),
                                    Maths::ToRadians(rotationDeg[2])
                                );
                            updated.SetTranslation(currentPos);
                            selected->SetWorldMatrix(updated);
                        }

                        InspectorRow("Scale");
                        double scale[3] = { currentScale.x, currentScale.y, currentScale.z };
                        constexpr double minScale = 0.001;
                        if (DragDoublesFormatted("##Scale", scale, 3, 0.02f, &minScale))
                        {
                            const Maths::Vec3D newScale(
                                std::max(minScale, scale[0]),
                                std::max(minScale, scale[1]),
                                std::max(minScale, scale[2])
                            );
                            Maths::Mat4x4D updated = Maths::Mat4x4D::Scale(newScale)
                                * Maths::Mat4x4D::RotationYawPitchRoll(
                                    currentEulerRad.y,
                                    currentEulerRad.x,
                                    currentEulerRad.z
                                );
                            updated.SetTranslation(currentPos);
                            selected->SetWorldMatrix(updated);
                        }

                        ImGui::EndTable();
                    }
                }

                if (auto* body = dynamic_cast<Engine::Body*>(selected.get()))
                {
                    DrawBodySection(*body, italicFont);
                    DrawColliderSection(*body, italicFont);
                    DrawOrbitStateSection(*body, context, italicFont);
                }

                if (auto* rigidBody = dynamic_cast<Engine::RigidBody*>(selected.get()))
                {
                    DrawRigidBodySection(*rigidBody);
                }

                if (auto* celestial = dynamic_cast<Engine::CelestialBody*>(selected.get()))
                {
                    DrawCelestialBodySection(*celestial);
                }

                if (auto* star = dynamic_cast<Engine::Star*>(selected.get()))
                {
                    DrawStarSection(*star, context, italicFont);
                }

                if (auto* planetoid = dynamic_cast<Engine::Planetoid*>(selected.get()))
                {
                    DrawPlanetoidSection(*planetoid);
                }

                if (auto* camera = dynamic_cast<Engine::Camera*>(selected.get()))
                {
                    DrawCameraSection(*camera, selected, context, italicFont);
                }

                if (auto* light = dynamic_cast<Engine::Light*>(selected.get()))
                {
                    DrawLightSection(*light, italicFont);
                }

                FlushDirtyMaterial();
                ImGui::PopID();
                ImGui::PopStyleVar(2);
            }
        }
        DrawCurrentWindowTabIcon(PanelIcon::ObjectInspector);
        ImGui::End();
    }
}
