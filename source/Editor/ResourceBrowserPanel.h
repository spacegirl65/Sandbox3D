// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "EditorContext.h"
#include "Engine/Assets.h"

#include <array>
#include <string>
#include <string_view>

struct ImFont;

namespace Sandbox3D::Editor
{
    // Renders the single-pane Resource Browser with search filter, collapsible folder hierarchy, drag-and-drop, and asset actions
    class ResourceBrowserPanel final
    {
    public:
        void Draw(EditorContext& context, bool& isOpen, ImFont* italicFont = nullptr);
        void ResetTransientState() noexcept;

    private:
        struct PendingActions
        {
            bool            refreshIndex{ false };
            std::string     createMaterialDirectory{};
            Engine::AssetId duplicateAssetId{};
            Engine::AssetId deleteAssetId{};
            Engine::AssetId reloadAssetId{};
        };

        void BeginRename(const Engine::AssetDirectoryEntry& entry);
        void CommitRename(EditorContext& context, const Engine::AssetDirectoryEntry& entry, PendingActions& pending);
        Engine::AssetId CreateNewMaterialInFolder(EditorContext& context, std::string_view logicalDirectory);
        Engine::AssetId DuplicateWorkspaceAsset(EditorContext& context, const Engine::AssetDirectoryEntry& entry);
        bool DeleteWorkspaceAsset(EditorContext& context, const Engine::AssetDirectoryEntry& entry);

        void DrawAssetRow(
            EditorContext& context,
            const Engine::AssetDirectoryEntry& entry,
            std::string_view displayLabelText,
            PendingActions& pending
        );

    private:
        std::array<char, 128> m_filter{};
        Engine::AssetId       m_renamingAssetId{};
        bool                  m_focusRenameInput{ false };
        std::array<char, 128> m_renameBuffer{};
    };
}
