// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "ResourceBrowserPanel.h"
#include "EditorWidgets.h"
#include "Renderer/Material.h"

#include <imgui.h>

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <format>
#include <map>
#include <vector>

#pragma comment(lib, "shell32.lib")

namespace Sandbox3D::Editor
{
    namespace
    {
        constexpr const char* ResourceBrowserWindowLabel = "      Resource Browser###Resource Browser";

        struct FolderTreeNode
        {
            std::string                                        name;
            std::string                                        logicalPath;
            std::filesystem::path                              diskDirectory;
            bool                                               canCreateMaterial{ false };
            std::map<std::string, FolderTreeNode>              subfolders;
            std::vector<const Engine::AssetDirectoryEntry*>    assets;
        };

        [[nodiscard]] const char* ResolveCategoryBadge(const Engine::AssetDirectoryEntry& entry) noexcept
        {
            switch (entry.category)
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
            case Engine::ArchiveCategory::Scenes:    return "Scene";
            case Engine::ArchiveCategory::Unknown:
            default:                                 return "File";
            }
        }

        [[nodiscard]] const char* ResolveDragPayloadType(Engine::ArchiveCategory category) noexcept
        {
            switch (category)
            {
            case Engine::ArchiveCategory::Meshes:    return AssetDragPayloadMesh;
            case Engine::ArchiveCategory::Materials: return AssetDragPayloadMaterial;
            case Engine::ArchiveCategory::Textures:  return AssetDragPayloadTexture;
            default:                                 return nullptr;
            }
        }

        [[nodiscard]] std::string_view ExtractFilenameView(std::string_view canonicalPath) noexcept
        {
            const size_t slashPos = canonicalPath.find_last_of('/');
            return (slashPos == std::string_view::npos) ? canonicalPath : canonicalPath.substr(slashPos + 1);
        }

        [[nodiscard]] std::string_view ExtractStemView(std::string_view filename) noexcept
        {
            const size_t dotPos = filename.find_last_of('.');
            return (dotPos == std::string_view::npos || dotPos == 0) ? filename : filename.substr(0, dotPos);
        }

        [[nodiscard]] std::string_view ExtractExtensionView(std::string_view filename) noexcept
        {
            const size_t dotPos = filename.find_last_of('.');
            return (dotPos == std::string_view::npos || dotPos == 0) ? std::string_view{} : filename.substr(dotPos);
        }

        [[nodiscard]] std::string ResolveDisplayPath(
            const Engine::AssetDirectoryEntry& entry,
            const std::filesystem::path& resourcesDiskRoot,
            const std::filesystem::path& shadersDiskRoot)
        {
            if (entry.isProcedural || entry.diskPath.empty())
            {
                return entry.canonicalPath;
            }

            std::error_code ec;
            if (entry.canonicalPath.starts_with("shaders/"))
            {
                const std::filesystem::path rel = std::filesystem::relative(entry.diskPath, shadersDiskRoot, ec);
                if (!ec && !rel.empty())
                {
                    return std::format("shaders/{}", rel.generic_string());
                }
                return std::format("shaders/{}", entry.diskPath.filename().string());
            }

            const std::filesystem::path rel = std::filesystem::relative(entry.diskPath, resourcesDiskRoot, ec);
            if (!ec && !rel.empty())
            {
                return rel.generic_string();
            }
            return entry.canonicalPath;
        }

        void ShowPathInExplorer(const std::filesystem::path& path, bool selectFile) noexcept
        {
            std::error_code ec;
            if (path.empty() || !std::filesystem::exists(path, ec))
            {
                return;
            }

            const std::filesystem::path absPath = std::filesystem::absolute(path, ec);
            if (ec)
            {
                return;
            }

            if (selectFile)
            {
                const std::wstring params = std::format(L"/select,\"{}\"", absPath.wstring());
                ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
            }
            else
            {
                ShellExecuteW(nullptr, L"open", absPath.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
        }

        [[nodiscard]] bool SendPathToRecycleBin(const std::filesystem::path& path) noexcept
        {
            std::error_code ec;
            if (path.empty() || !std::filesystem::exists(path, ec))
            {
                return false;
            }

            const std::filesystem::path absPath = std::filesystem::absolute(path, ec);
            if (ec)
            {
                return false;
            }

            // SHFileOperationW requires a double-null-terminated path list
            std::wstring doubleNullPath = absPath.wstring();
            doubleNullPath.push_back(L'\0');

            SHFILEOPSTRUCTW fileOp{};
            fileOp.wFunc  = FO_DELETE;
            fileOp.pFrom  = doubleNullPath.c_str();
            fileOp.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;

            const int result = SHFileOperationW(&fileOp);
            return result == 0 && !fileOp.fAnyOperationsAborted;
        }

        void InsertPathIntoTree(
            FolderTreeNode& root,
            std::string_view relativePath,
            std::string_view baseLogicalPrefix,
            const std::filesystem::path& rootDiskDirectory,
            bool allowMaterialCreation,
            const Engine::AssetDirectoryEntry* entry)
        {
            FolderTreeNode* cursor = &root;
            std::string accumulatedLogical(baseLogicalPrefix);
            std::filesystem::path accumulatedDisk = rootDiskDirectory;

            size_t start = 0;
            while (start < relativePath.size())
            {
                const size_t slash = relativePath.find('/', start);
                if (slash == std::string_view::npos)
                {
                    if (entry)
                    {
                        cursor->assets.push_back(entry);
                    }
                    return;
                }

                const std::string segment(relativePath.substr(start, slash - start));
                if (!segment.empty())
                {
                    if (!accumulatedLogical.empty())
                    {
                        accumulatedLogical += '/';
                    }
                    accumulatedLogical += segment;

                    if (!accumulatedDisk.empty())
                    {
                        accumulatedDisk /= segment;
                    }

                    FolderTreeNode& child = cursor->subfolders[segment];
                    if (child.name.empty())
                    {
                        child.name              = segment;
                        child.logicalPath       = accumulatedLogical;
                        child.diskDirectory     = accumulatedDisk;
                        child.canCreateMaterial = allowMaterialCreation;
                    }
                    cursor = &child;
                }

                start = slash + 1;
            }
        }

        void PopulateDiskDirectories(
            FolderTreeNode& root,
            const std::filesystem::path& diskRoot,
            std::string_view baseLogicalPrefix,
            bool allowMaterialCreation)
        {
            std::error_code ec;
            if (diskRoot.empty() || !std::filesystem::exists(diskRoot, ec) || !std::filesystem::is_directory(diskRoot, ec))
            {
                return;
            }

            for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(
                     diskRoot,
                     std::filesystem::directory_options::skip_permission_denied,
                     ec))
            {
                if (!dirEntry.is_directory(ec))
                {
                    continue;
                }

                const std::filesystem::path rel = std::filesystem::relative(dirEntry.path(), diskRoot, ec);
                if (ec || rel.empty())
                {
                    continue;
                }

                InsertPathIntoTree(
                    root,
                    rel.generic_string() + '/',
                    baseLogicalPrefix,
                    diskRoot,
                    allowMaterialCreation,
                    nullptr
                );
            }
        }
    }

    void ResourceBrowserPanel::ResetTransientState() noexcept
    {
        m_renamingAssetId  = {};
        m_focusRenameInput = false;
    }

    void ResourceBrowserPanel::BeginRename(const Engine::AssetDirectoryEntry& entry)
    {
        if (entry.isProcedural || entry.diskPath.empty())
        {
            return;
        }

        m_renamingAssetId  = entry.id;
        m_focusRenameInput = true;

        const std::string_view filename = ExtractFilenameView(entry.canonicalPath);
        const std::string_view stem     = ExtractStemView(filename);
        const size_t copyLen            = std::min(stem.size(), m_renameBuffer.size() - 1);
        std::memcpy(m_renameBuffer.data(), stem.data(), copyLen);
        m_renameBuffer[copyLen] = '\0';
    }

    void ResourceBrowserPanel::CommitRename(
        EditorContext& context,
        const Engine::AssetDirectoryEntry& entry,
        PendingActions& pending)
    {
        m_renamingAssetId = {};
        if (entry.isProcedural || entry.diskPath.empty() || m_renameBuffer[0] == '\0')
        {
            return;
        }

        std::string newStem(m_renameBuffer.data());
        std::erase_if(newStem, [](char c)
        {
            return c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|';
        });
        if (newStem.empty())
        {
            return;
        }

        const std::string_view oldFilename = ExtractFilenameView(entry.canonicalPath);
        const std::string_view ext         = ExtractExtensionView(oldFilename);
        const std::string newFilename      = std::string(newStem) + std::string(ext);

        const std::filesystem::path newDiskPath = entry.diskPath.parent_path() / newFilename;
        std::error_code ec;
        if (newDiskPath == entry.diskPath || std::filesystem::exists(newDiskPath, ec))
        {
            return;
        }

        std::filesystem::rename(entry.diskPath, newDiskPath, ec);
        if (ec)
        {
            return;
        }

        if (entry.category == Engine::ArchiveCategory::Materials)
        {
            if (auto mat = Renderer::Material::LoadFromFile(newDiskPath))
            {
                mat->SetName(newStem);
                (void)mat->SaveToTextFile(newDiskPath);
            }
        }

        const size_t lastSlash = entry.canonicalPath.find_last_of('/');
        const std::string newCanonical = Engine::CanonicaliseAssetPath(
            (lastSlash == std::string::npos)
                ? newFilename
                : (entry.canonicalPath.substr(0, lastSlash + 1) + newFilename)
        );
        context.SelectAsset(Engine::AssetId::FromPath(newCanonical));
        pending.refreshIndex = true;
    }

    Engine::AssetId ResourceBrowserPanel::CreateNewMaterialInFolder(
        EditorContext& context,
        std::string_view logicalDirectory)
    {
        if (Engine::Assets::GetOperatingMode() != Engine::AssetOperatingMode::Editor)
        {
            return {};
        }

        const std::string cleanDir = Engine::CanonicaliseAssetPath(logicalDirectory);
        const std::string targetDir = cleanDir.empty() ? std::string("shared/materials") : cleanDir;

        std::string candidatePath;
        std::string candidateName;
        for (uint32_t suffix = 1; suffix < 1000u; ++suffix)
        {
            candidateName = (suffix == 1u) ? "NewMaterial" : std::format("NewMaterial{}", suffix);
            const std::string fileStem = (suffix == 1u) ? "new_material" : std::format("new_material_{}", suffix);
            candidatePath = std::format("{}/{}.mat", targetDir, fileStem);

            if (!Engine::Assets::FindDirectoryEntry(candidatePath))
            {
                break;
            }
        }

        Renderer::Material newMaterial(candidateName);
        newMaterial.SetShaderName("StandardPBR");
        newMaterial.SetLightChannels(Engine::LightChannel::Default | Engine::LightChannel::Character);

        const auto handle = Engine::Assets::CreateMaterial(candidatePath, std::move(newMaterial), true);
        if (!handle.IsValid())
        {
            return {};
        }

        const Engine::AssetId createdId = Engine::Assets::GetId(handle);
        context.SelectAsset(createdId);
        if (const auto* entry = Engine::Assets::FindDirectoryEntry(createdId))
        {
            BeginRename(*entry);
        }
        return createdId;
    }

    Engine::AssetId ResourceBrowserPanel::DuplicateWorkspaceAsset(
        EditorContext& context,
        const Engine::AssetDirectoryEntry& entry)
    {
        if (entry.isProcedural || entry.diskPath.empty())
        {
            return {};
        }

        std::error_code ec;
        if (!std::filesystem::exists(entry.diskPath, ec))
        {
            return {};
        }

        const std::string_view filename = ExtractFilenameView(entry.canonicalPath);
        const std::string_view stem     = ExtractStemView(filename);
        const std::string_view ext      = ExtractExtensionView(filename);
        const size_t slashPos           = entry.canonicalPath.find_last_of('/');
        const std::string parentLogical = (slashPos == std::string::npos) ? std::string{} : entry.canonicalPath.substr(0, slashPos);

        std::filesystem::path copyDiskPath;
        std::string copyStem;
        std::string copyCanonical;

        for (uint32_t suffix = 1; suffix < 1000u; ++suffix)
        {
            copyStem = (suffix == 1u) ? std::format("{}_copy", stem) : std::format("{}_copy_{}", stem, suffix);
            const std::string copyFilename = copyStem + std::string(ext);
            copyDiskPath = entry.diskPath.parent_path() / copyFilename;
            if (!std::filesystem::exists(copyDiskPath, ec))
            {
                copyCanonical = Engine::CanonicaliseAssetPath(
                    parentLogical.empty() ? copyFilename : std::format("{}/{}", parentLogical, copyFilename)
                );
                break;
            }
        }

        if (copyCanonical.empty())
        {
            return {};
        }

        std::filesystem::copy_file(entry.diskPath, copyDiskPath, std::filesystem::copy_options::none, ec);
        if (ec)
        {
            return {};
        }

        if (entry.category == Engine::ArchiveCategory::Materials)
        {
            if (auto duplicated = Renderer::Material::LoadFromFile(copyDiskPath))
            {
                duplicated->SetName(copyStem);
                (void)duplicated->SaveToTextFile(copyDiskPath);
            }
        }

        Engine::Assets::RefreshWorkspaceIndex();
        const Engine::AssetId duplicatedId = Engine::AssetId::FromPath(copyCanonical);
        context.SelectAsset(duplicatedId);
        return duplicatedId;
    }

    bool ResourceBrowserPanel::DeleteWorkspaceAsset(
        EditorContext& context,
        const Engine::AssetDirectoryEntry& entry)
    {
        if (entry.isProcedural || entry.diskPath.empty() ||
            Engine::Assets::GetOperatingMode() != Engine::AssetOperatingMode::Editor ||
            entry.category == Engine::ArchiveCategory::Shaders)
        {
            return false;
        }

        if (!SendPathToRecycleBin(entry.diskPath))
        {
            return false;
        }

        if (context.selectedAssetId == entry.id)
        {
            context.selectedAssetId = {};
        }
        if (m_renamingAssetId == entry.id)
        {
            m_renamingAssetId = {};
        }

        Engine::Assets::RefreshWorkspaceIndex();
        return true;
    }

    void ResourceBrowserPanel::DrawAssetRow(
        EditorContext& context,
        const Engine::AssetDirectoryEntry& entry,
        std::string_view displayLabelText,
        PendingActions& pending)
    {
        const bool isSelected     = (entry.id == context.selectedAssetId);
        const ImU32 mutedColour   = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        const ImU32 rowIconColour = entry.isProcedural ? mutedColour : PanelIconColour;
        const float iconSize      = ImGui::GetFontSize() * 0.80f;
        const AssetItemIcon icon  = ResolveAssetItemIcon(entry.category);

        if (m_renamingAssetId == entry.id)
        {
            ImGui::PushID(static_cast<int>(entry.id.Value() & 0x7FFFFFFFull));
            const float indentOffset = ImGui::GetTreeNodeToLabelSpacing();
            const float rowStartX    = ImGui::GetCursorScreenPos().x + indentOffset;
            const float rowCenterY   = ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight() * 0.5f;

            DrawAssetItemIcon(
                ImGui::GetWindowDrawList(),
                icon,
                ImVec2(rowStartX + iconSize * 0.5f, rowCenterY),
                iconSize,
                rowIconColour
            );

            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indentOffset + iconSize + 6.0f);
            ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x));
            if (m_focusRenameInput)
            {
                ImGui::SetKeyboardFocusHere();
                m_focusRenameInput = false;
            }

            const bool enterPressed = ImGui::InputText(
                "##RenameAsset",
                m_renameBuffer.data(),
                m_renameBuffer.size(),
                ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll
            );

            if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            {
                m_renamingAssetId = {};
            }
            else if (enterPressed || ImGui::IsItemDeactivatedAfterEdit())
            {
                CommitRename(context, entry, pending);
            }
            ImGui::PopID();
            return;
        }

        ImGuiTreeNodeFlags leafFlags =
            ImGuiTreeNodeFlags_Leaf |
            ImGuiTreeNodeFlags_NoTreePushOnOpen |
            ImGuiTreeNodeFlags_SpanAvailWidth;
        if (isSelected)
        {
            leafFlags |= ImGuiTreeNodeFlags_Selected;
        }

        const std::string paddedLabel = std::format("     {}", displayLabelText);

        if (isSelected)
        {
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::GetStyleColorVec4(ImGuiCol_Header));
        }
        ImGui::TreeNodeEx(
            reinterpret_cast<const void*>(static_cast<uintptr_t>(entry.id.Value())),
            leafFlags,
            "%s",
            paddedLabel.c_str()
        );
        if (isSelected)
        {
            ImGui::PopStyleColor();
        }

        const bool leftClicked  = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        const bool rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
        if (leftClicked || rightClicked)
        {
            context.SelectAsset(entry.id);
            if (entry.category == Engine::ArchiveCategory::Materials)
            {
                (void)Engine::Assets::Load<Renderer::Material>(entry.canonicalPath);
            }
        }

        const bool isLooseEditable = !entry.isProcedural &&
            !entry.diskPath.empty() &&
            Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Editor &&
            entry.category != Engine::ArchiveCategory::Shaders;

        if (isLooseEditable && ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            BeginRename(entry);
        }

        // ImGui drag-and-drop source for .mesh, .mat, and .dds rows
        if (const char* payloadType = ResolveDragPayloadType(entry.category))
        {
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                const uint64_t rawId = entry.id.Value();
                ImGui::SetDragDropPayload(payloadType, &rawId, sizeof(rawId));
                ImGui::TextUnformatted(entry.canonicalPath.c_str());
                ImGui::EndDragDropSource();
            }
        }

        const float itemMinX    = ImGui::GetItemRectMin().x;
        const float itemMaxX    = ImGui::GetItemRectMax().x;
        const float itemMinY    = ImGui::GetItemRectMin().y;
        const float itemMaxY    = ImGui::GetItemRectMax().y;
        const float labelStartX = itemMinX + ImGui::GetTreeNodeToLabelSpacing();

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        DrawAssetItemIcon(
            drawList,
            icon,
            ImVec2(labelStartX + iconSize * 0.5f, (itemMinY + itemMaxY) * 0.5f),
            iconSize,
            rowIconColour
        );

        // Right-aligned muted asset category badge matching SceneHierarchyPanel
        const char* badgeText      = ResolveCategoryBadge(entry);
        const float badgeWidth     = ImGui::CalcTextSize(badgeText).x;
        const float rightPadding   = ImGui::GetStyle().FramePadding.x;
        const float textEndMinX    = labelStartX + ImGui::CalcTextSize(paddedLabel.c_str()).x + rightPadding;
        const float badgeX         = itemMaxX - rightPadding - badgeWidth;
        if (badgeX > textEndMinX)
        {
            const float badgeY = (itemMinY + itemMaxY - ImGui::GetFontSize()) * 0.5f;
            drawList->AddText(ImVec2(badgeX, badgeY), mutedColour, badgeText);
        }

        if (ImGui::BeginPopupContextItem())
        {
            if (CompactMenuItem("Rename", "F2", isLooseEditable))
            {
                BeginRename(entry);
            }
            if (CompactMenuItem("Duplicate", "Ctrl+D", isLooseEditable))
            {
                pending.duplicateAssetId = entry.id;
            }
            if (CompactMenuItem("Reload", nullptr, !entry.isProcedural))
            {
                pending.reloadAssetId = entry.id;
            }
            if (CompactMenuItem("Delete", nullptr, isLooseEditable))
            {
                pending.deleteAssetId = entry.id;
            }
            ImGui::Separator();
            if (CompactMenuItem("Show in Explorer", nullptr, !entry.diskPath.empty()))
            {
                ShowPathInExplorer(entry.diskPath, true);
            }
            ImGui::EndPopup();
        }
    }

    void ResourceBrowserPanel::Draw(EditorContext& context, bool& isOpen, ImFont* italicFont)
    {
        if (ImGui::Begin(ResourceBrowserWindowLabel, &isOpen))
        {
            if (!Engine::Assets::IsInitialised())
            {
                ImGui::TextDisabled("Asset system not initialised.");
            }
            else
            {
                if (context.selectedAssetId.IsValid() && !Engine::Assets::FindDirectoryEntry(context.selectedAssetId))
                {
                    context.selectedAssetId = {};
                }
                if (m_renamingAssetId.IsValid() && !Engine::Assets::FindDirectoryEntry(m_renamingAssetId))
                {
                    ResetTransientState();
                }

                PendingActions pending{};

                // Header bar: Search filter + '+' creation/refresh button
                const ImGuiStyle& style     = ImGui::GetStyle();
                const bool hasFilter        = (m_filter[0] != '\0');
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, 2.0f));
                const float buttonSize      = ImGui::GetFrameHeight();
                const float availWidth      = ImGui::GetContentRegionAvail().x;
                const float reservedRight   = buttonSize + style.ItemSpacing.x + (hasFilter ? (buttonSize + style.ItemSpacing.x) : 0.0f);
                const float filterWidth     = std::max(40.0f, availWidth - reservedRight);

                ImGui::SetNextItemWidth(filterWidth);
                ImGui::InputText("##ResourceFilter", m_filter.data(), m_filter.size());
                if (!hasFilter)
                {
                    const ImVec2 boxMin = ImGui::GetItemRectMin();
                    const ImVec2 boxMax = ImGui::GetItemRectMax();
                    ImFont* hintFont    = italicFont ? italicFont : ImGui::GetFont();
                    const float fontSz  = ImGui::GetFontSize();
                    const ImVec2 hintPos(boxMin.x + style.FramePadding.x, (boxMin.y + boxMax.y - fontSz) * 0.5f);
                    ImGui::GetWindowDrawList()->AddText(
                        hintFont,
                        fontSz,
                        hintPos,
                        ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        "Search"
                    );
                }
                if (hasFilter)
                {
                    ImGui::SameLine();
                    if (ImGui::Button("X##ClearResourceFilter", ImVec2(buttonSize, buttonSize)))
                    {
                        m_filter[0] = '\0';
                    }
                    ImGui::SetItemTooltip("Clear filter");
                }

                ImGui::SameLine();
                if (ImGui::Button("##ResourceBrowserAdd", ImVec2(buttonSize, buttonSize)))
                {
                    ImGui::OpenPopup("##ResourceBrowserAddPopup");
                }
                {
                    const ImVec2 btnMin = ImGui::GetItemRectMin();
                    const ImVec2 btnMax = ImGui::GetItemRectMax();
                    const float cx      = std::floor((btnMin.x + btnMax.x) * 0.5f) + 0.5f;
                    const float cy      = std::floor((btnMin.y + btnMax.y) * 0.5f) + 0.5f;
                    const float arm     = std::max(3.5f, std::floor(buttonSize * 0.22f));
                    const ImU32 iconCol = ImGui::GetColorU32(ImGuiCol_Text);
                    ImDrawList* dl      = ImGui::GetWindowDrawList();
                    dl->AddLine(ImVec2(cx - arm, cy), ImVec2(cx + arm, cy), iconCol, 1.4f);
                    dl->AddLine(ImVec2(cx, cy - arm), ImVec2(cx, cy + arm), iconCol, 1.4f);
                }
                ImGui::SetItemTooltip("Create or refresh resources");
                ImGui::PopStyleVar();

                if (ImGui::BeginPopup("##ResourceBrowserAddPopup"))
                {
                    if (CompactMenuItem("New Material", nullptr, Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Editor))
                    {
                        pending.createMaterialDirectory = "shared/materials";
                    }
                    ImGui::Separator();
                    if (CompactMenuItem("Refresh"))
                    {
                        pending.refreshIndex = true;
                    }
                    ImGui::EndPopup();
                }

                ImGui::Separator();

                // Keyboard shortcuts when Resource Browser has focus
                if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
                    !ImGui::GetIO().WantTextInput &&
                    context.selectedAssetId.IsValid())
                {
                    if (const auto* selectedEntry = Engine::Assets::FindDirectoryEntry(context.selectedAssetId))
                    {
                        const bool isLooseEditable = !selectedEntry->isProcedural &&
                            !selectedEntry->diskPath.empty() &&
                            Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Editor &&
                            selectedEntry->category != Engine::ArchiveCategory::Shaders;

                        if (isLooseEditable && ImGui::IsKeyPressed(ImGuiKey_F2))
                        {
                            BeginRename(*selectedEntry);
                        }
                        else if (isLooseEditable && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false))
                        {
                            pending.duplicateAssetId = selectedEntry->id;
                        }
                    }
                }

                const auto entries = Engine::Assets::GetDirectoryEntries();
                const std::string_view filterView(m_filter.data());
                const std::filesystem::path resourcesDiskRoot = std::filesystem::current_path() / "resources";
                const std::filesystem::path shadersDiskRoot   = std::filesystem::current_path() / "source" / "Shaders";

                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
                if (ImGui::BeginChild("##ResourceTreeScroll", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None))
                {
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
                ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImGui::GetStyleColorVec4(ImGuiCol_Header));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, 4.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, 3.0f));
                ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing, 16.0f);

                if (!filterView.empty())
                {
                    // Flattened search results showing relative paths with on-disk casing
                    bool anyMatched = false;
                    for (const auto& entry : entries)
                    {
                        if (ContainsCaseInsensitive(entry.canonicalPath, filterView))
                        {
                            anyMatched = true;
                            const std::string displayPath = ResolveDisplayPath(entry, resourcesDiskRoot, shadersDiskRoot);
                            DrawAssetRow(context, entry, displayPath, pending);
                        }
                    }

                    if (!anyMatched)
                    {
                        ImGui::TextDisabled("No matching resources.");
                    }
                }
                else
                {
                    FolderTreeNode resourcesRoot{
                        .name              = "resources",
                        .logicalPath       = "",
                        .diskDirectory     = resourcesDiskRoot,
                        .canCreateMaterial = true
                    };

                    // Always populate top-level ergonomic workspace directories
                    for (const char* topFolder : { "entities", "environment", "shared" })
                    {
                        resourcesRoot.subfolders[topFolder] = FolderTreeNode{
                            .name              = topFolder,
                            .logicalPath       = topFolder,
                            .diskDirectory     = resourcesDiskRoot / topFolder,
                            .canCreateMaterial = true
                        };
                    }

                    FolderTreeNode shadersRoot{
                        .name              = "shaders",
                        .logicalPath       = "shaders",
                        .diskDirectory     = shadersDiskRoot,
                        .canCreateMaterial = false
                    };

                    FolderTreeNode primitiveRoot{
                        .name              = "primitive",
                        .logicalPath       = "primitive",
                        .diskDirectory     = {},
                        .canCreateMaterial = false
                    };

                    if (Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Editor)
                    {
                        PopulateDiskDirectories(resourcesRoot, resourcesDiskRoot, "", true);
                        PopulateDiskDirectories(shadersRoot, shadersDiskRoot, "shaders", false);
                    }

                    for (const auto& entry : entries)
                    {
                        const std::string displayPath = ResolveDisplayPath(entry, resourcesDiskRoot, shadersDiskRoot);
                        if (entry.isProcedural || entry.canonicalPath.starts_with("primitive/"))
                        {
                            constexpr std::string_view primitivePrefix = "primitive/";
                            const std::string_view rel = displayPath.starts_with(primitivePrefix)
                                ? std::string_view(displayPath).substr(primitivePrefix.size())
                                : std::string_view(displayPath);
                            InsertPathIntoTree(primitiveRoot, rel, "primitive", {}, false, &entry);
                        }
                        else if (entry.canonicalPath.starts_with("shaders/"))
                        {
                            const std::string_view rel = displayPath.starts_with("shaders/")
                                ? std::string_view(displayPath).substr(8)
                                : std::string_view(displayPath);
                            InsertPathIntoTree(shadersRoot, rel, "shaders", shadersDiskRoot, false, &entry);
                        }
                        else
                        {
                            InsertPathIntoTree(resourcesRoot, displayPath, "", resourcesDiskRoot, true, &entry);
                        }
                    }

                    auto drawFolderRecursive = [&](auto& self, const FolderTreeNode& folder, bool defaultOpen) -> void
                    {
                        const bool isEmptyFolder = folder.subfolders.empty() && folder.assets.empty();
                        ImGuiTreeNodeFlags folderFlags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
                        if (isEmptyFolder)
                        {
                            folderFlags |= ImGuiTreeNodeFlags_Leaf;
                        }
                        else if (defaultOpen)
                        {
                            folderFlags |= ImGuiTreeNodeFlags_DefaultOpen;
                        }

                        const std::string treeId      = std::format("##Folder_{}_{}", folder.logicalPath, folder.name);
                        const std::string folderLabel = std::format("     {}", folder.name);
                        const bool open               = ImGui::TreeNodeEx(treeId.c_str(), folderFlags, "%s", folderLabel.c_str());

                        const float minX        = ImGui::GetItemRectMin().x;
                        const float minY        = ImGui::GetItemRectMin().y;
                        const float maxY        = ImGui::GetItemRectMax().y;
                        const float labelStartX = minX + ImGui::GetTreeNodeToLabelSpacing();
                        const float iconSize    = ImGui::GetFontSize() * 0.80f;
                        DrawAssetItemIcon(
                            ImGui::GetWindowDrawList(),
                            AssetItemIcon::Folder,
                            ImVec2(labelStartX + iconSize * 0.5f, (minY + maxY) * 0.5f),
                            iconSize,
                            PanelIconColour
                        );

                        if (ImGui::BeginPopupContextItem())
                        {
                            if (folder.canCreateMaterial &&
                                CompactMenuItem("Create Material Here", nullptr, Engine::Assets::GetOperatingMode() == Engine::AssetOperatingMode::Editor))
                            {
                                pending.createMaterialDirectory = folder.logicalPath.empty() ? "shared/materials" : folder.logicalPath;
                            }
                            if (CompactMenuItem("Refresh"))
                            {
                                pending.refreshIndex = true;
                            }
                            if (!folder.diskDirectory.empty())
                            {
                                ImGui::Separator();
                                if (CompactMenuItem("Show in Explorer"))
                                {
                                    ShowPathInExplorer(folder.diskDirectory, false);
                                }
                            }
                            ImGui::EndPopup();
                        }

                        if (open)
                        {
                            for (const auto& [subName, subfolder] : folder.subfolders)
                            {
                                (void)subName;
                                self(self, subfolder, false);
                            }

                            for (const Engine::AssetDirectoryEntry* assetEntry : folder.assets)
                            {
                                if (assetEntry)
                                {
                                    const std::string displayFilename = !assetEntry->diskPath.empty()
                                        ? assetEntry->diskPath.filename().string()
                                        : std::string(ExtractFilenameView(assetEntry->canonicalPath));
                                    DrawAssetRow(context, *assetEntry, displayFilename, pending);
                                }
                            }
                            ImGui::TreePop();
                        }
                    };

                    drawFolderRecursive(drawFolderRecursive, resourcesRoot, true);
                    if (!shadersRoot.subfolders.empty() || !shadersRoot.assets.empty())
                    {
                        drawFolderRecursive(drawFolderRecursive, shadersRoot, false);
                    }
                    if (!primitiveRoot.subfolders.empty() || !primitiveRoot.assets.empty())
                    {
                        drawFolderRecursive(drawFolderRecursive, primitiveRoot, false);
                    }
                }

                ImGui::PopStyleVar(3);
                ImGui::PopStyleColor(2);

                if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered())
                {
                    context.selectedAssetId = {};
                    m_renamingAssetId       = {};
                }
                }
                ImGui::EndChild();
                ImGui::PopStyleColor();

                // Execute deferred mutations outside iteration over GetDirectoryEntries()
                if (!pending.createMaterialDirectory.empty())
                {
                    (void)CreateNewMaterialInFolder(context, pending.createMaterialDirectory);
                }
                if (pending.duplicateAssetId.IsValid())
                {
                    if (const auto* srcEntry = Engine::Assets::FindDirectoryEntry(pending.duplicateAssetId))
                    {
                        const Engine::AssetDirectoryEntry snapshot = *srcEntry;
                        (void)DuplicateWorkspaceAsset(context, snapshot);
                    }
                }
                if (pending.deleteAssetId.IsValid())
                {
                    if (const auto* targetEntry = Engine::Assets::FindDirectoryEntry(pending.deleteAssetId))
                    {
                        const Engine::AssetDirectoryEntry snapshot = *targetEntry;
                        (void)DeleteWorkspaceAsset(context, snapshot);
                    }
                }
                if (pending.reloadAssetId.IsValid())
                {
                    (void)Engine::Assets::Reload(pending.reloadAssetId);
                }
                if (pending.refreshIndex)
                {
                    Engine::Assets::RefreshWorkspaceIndex();
                }
            }
        }
        DrawCurrentWindowTabIcon(PanelIcon::ResourceBrowser);
        ImGui::End();
    }
}
