// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "EditorContext.h"
#include "Engine/AssetHandle.h"

struct ImFont;

namespace Sandbox3D::Renderer
{
    class Material;
}

namespace Sandbox3D::Editor
{
    // Renders the Object Inspector panel for the currently selected scene object or workspace asset
    class ObjectInspectorPanel final
    {
    public:
        void Draw(EditorContext& context, bool& isOpen, ImFont* italicFont = nullptr);

    private:
        void FlushDirtyMaterial(Engine::AssetHandle<Renderer::Material> activeHandle = {});

    private:
        Engine::AssetHandle<Renderer::Material> m_dirtyMaterialHandle{};
    };
}
