// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "SpatialCell.h"
#include "LightChannel.h"

#include <algorithm>

namespace Sandbox3D::Engine
{
    SpatialCell::SpatialCell(const CellCoord& coord, double baseCellSize)
        : m_coord(coord)
        , m_size(coord.GetCellSize(baseCellSize))
        , m_center(coord.GetCenter(baseCellSize))
        , m_bounds(coord.GetBounds(baseCellSize))
        , m_worldMatrix(Mat4x4D::Translation(m_center))
    {
    }

    void SpatialCell::SetMesh(std::shared_ptr<Renderer::Mesh> mesh) noexcept
    {
        m_mesh = std::move(mesh);
    }

    void SpatialCell::SetMaterial(std::shared_ptr<Renderer::Material> material) noexcept
    {
        m_material = std::move(material);
    }

    void SpatialCell::AddEntity(std::shared_ptr<Base> entity)
    {
        if (!entity)
        {
            return;
        }

        const uint32_t id = entity->GetId();
        const bool alreadyPresent = std::any_of(m_entities.begin(), m_entities.end(), [id](const std::shared_ptr<Base>& existing) {
            return existing && existing->GetId() == id;
        });
        if (alreadyPresent)
        {
            return;
        }

        if (entity->IsStatic())
        {
            ++m_staticEntityCount;
        }
        m_entities.push_back(std::move(entity));
    }

    void SpatialCell::RemoveEntity(uint32_t id)
    {
        size_t removedStatic = 0u;
        std::erase_if(m_entities, [id, &removedStatic](const std::shared_ptr<Base>& entity) {
            if (entity && entity->GetId() == id)
            {
                if (entity->IsStatic())
                {
                    ++removedStatic;
                }
                return true;
            }
            return false;
        });

        m_staticEntityCount = (m_staticEntityCount >= removedStatic) ? (m_staticEntityCount - removedStatic) : 0u;
    }

    void SpatialCell::ClearEntities() noexcept
    {
        m_entities.clear();
        m_staticEntityCount = 0u;
    }

    Mat4x4 SpatialCell::CalculateCameraRelativeWorld(const Vec3D& cameraPosition) const noexcept
    {
        return Mat4x4D::CreateCameraRelativeWorld(m_worldMatrix, cameraPosition);
    }

    Renderer::RenderItem SpatialCell::CreateRenderItem() const noexcept
    {
        Renderer::RenderItem item;
        item.mesh          = m_mesh;
        item.material      = m_material ? m_material : Renderer::Material::CreateTerrain();
        item.worldMatrix   = m_worldMatrix;
        item.lightChannels = LightChannel::Terrain;
        item.isVisible     = m_isVisible && (m_mesh != nullptr);
        item.name          = "SpatialCell_" + std::to_string(m_coord.level) + "_" +
                           std::to_string(m_coord.x) + "_" +
                           std::to_string(m_coord.y) + "_" +
                           std::to_string(m_coord.z);
        return item;
    }

    Renderer::RenderItem SpatialCell::CreateDebugRenderItem(
        AssetHandle<Renderer::Mesh> debugMeshHandle,
        AssetHandle<Renderer::Material> debugMaterialHandle
    ) const noexcept
    {
        Renderer::RenderItem item;
        item.meshHandle     = debugMeshHandle;
        item.materialHandle = debugMaterialHandle;
        item.worldMatrix    = Mat4x4D::Scale(m_size, m_size, m_size) * Mat4x4D::Translation(m_center);
        item.isVisible      = item.HasMesh();
        item.name           = "DebugSpatialCell_" + std::to_string(m_coord.level) + "_" +
                              std::to_string(m_coord.x) + "_" +
                              std::to_string(m_coord.y) + "_" +
                              std::to_string(m_coord.z);
        return item;
    }

    Renderer::RenderItem SpatialCell::CreateDebugRenderItem(
        std::shared_ptr<Renderer::Mesh> debugMesh,
        std::shared_ptr<Renderer::Material> debugMaterial
    ) const noexcept
    {
        Renderer::RenderItem item;
        item.mesh        = std::move(debugMesh);
        item.material    = std::move(debugMaterial);
        item.worldMatrix = Mat4x4D::Scale(m_size, m_size, m_size) * Mat4x4D::Translation(m_center);
        item.isVisible   = (item.mesh != nullptr);
        item.name        = "DebugSpatialCell_" + std::to_string(m_coord.level) + "_" +
                           std::to_string(m_coord.x) + "_" +
                           std::to_string(m_coord.y) + "_" +
                           std::to_string(m_coord.z);
        return item;
    }
}
