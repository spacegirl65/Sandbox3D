// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "SpatialGrid.h"

namespace Sandbox3D::Engine
{
    SpatialGrid::SpatialGrid(double baseCellSize)
        : m_baseCellSize(baseCellSize > 0.0 ? baseCellSize : 500.0)
    {
    }

    void SpatialGrid::SetBaseCellSize(double baseCellSize) noexcept
    {
        if (baseCellSize > 0.0)
        {
            m_baseCellSize = baseCellSize;
        }
    }

    std::shared_ptr<SpatialCell> SpatialGrid::GetOrCreateCell(const CellCoord& coord)
    {
        auto it = m_cells.find(coord);
        if (it != m_cells.end())
        {
            return it->second;
        }

        auto cell = std::make_shared<SpatialCell>(coord, m_baseCellSize);
        m_cells.emplace(coord, cell);
        return cell;
    }

    std::shared_ptr<SpatialCell> SpatialGrid::FindCell(const CellCoord& coord) const noexcept
    {
        auto it = m_cells.find(coord);
        if (it != m_cells.end())
        {
            return it->second;
        }
        return nullptr;
    }

    bool SpatialGrid::RemoveCell(const CellCoord& coord)
    {
        return m_cells.erase(coord) > 0;
    }

    void SpatialGrid::Clear() noexcept
    {
        m_cells.clear();
        m_entityLocations.clear();
        m_staticEntityIds.clear();
    }

    CellCoord SpatialGrid::GetCellCoord(const Vec3D& worldPosition, uint32_t level) const noexcept
    {
        return CellCoord::FromWorldPosition(worldPosition, level, m_baseCellSize);
    }

    BoundingBoxD SpatialGrid::GetCellBounds(const CellCoord& coord) const noexcept
    {
        return coord.GetBounds(m_baseCellSize);
    }

    Vec3D SpatialGrid::GetCellCenter(const CellCoord& coord) const noexcept
    {
        return coord.GetCenter(m_baseCellSize);
    }

    void SpatialGrid::InsertEntity(const std::shared_ptr<Base>& entity, const Vec3D& position)
    {
        if (!entity)
        {
            return;
        }

        const uint32_t id = entity->GetId();
        RemoveEntity(id);

        const CellCoord coord = GetCellCoord(position);
        auto cell = GetOrCreateCell(coord);
        cell->AddEntity(entity);
        m_entityLocations[id] = coord;
        if (entity->IsStatic())
        {
            m_staticEntityIds.insert(id);
        }
    }

    void SpatialGrid::UpdateEntity(const std::shared_ptr<Base>& entity, const Vec3D& position)
    {
        if (!entity)
        {
            return;
        }

        // Static entities remain pinned to their inserted cell during simulation ticks
        if (m_staticEntityIds.contains(entity->GetId()))
        {
            return;
        }

        RelocateEntity(entity, position);
    }

    void SpatialGrid::RelocateEntity(const std::shared_ptr<Base>& entity, const Vec3D& position)
    {
        if (!entity)
        {
            return;
        }

        const uint32_t id = entity->GetId();
        const CellCoord newCoord = GetCellCoord(position);

        auto it = m_entityLocations.find(id);
        if (it != m_entityLocations.end())
        {
            if (it->second == newCoord)
            {
                return;
            }

            if (auto oldCell = FindCell(it->second))
            {
                oldCell->RemoveEntity(id);
            }
        }

        auto newCell = GetOrCreateCell(newCoord);
        newCell->AddEntity(entity);
        m_entityLocations[id] = newCoord;
        if (entity->IsStatic())
        {
            m_staticEntityIds.insert(id);
        }
        else
        {
            m_staticEntityIds.erase(id);
        }
    }

    void SpatialGrid::RemoveEntity(uint32_t entityId)
    {
        auto it = m_entityLocations.find(entityId);
        if (it != m_entityLocations.end())
        {
            if (auto cell = FindCell(it->second))
            {
                cell->RemoveEntity(entityId);
            }
            m_entityLocations.erase(it);
        }
        m_staticEntityIds.erase(entityId);
    }

    void SpatialGrid::QueryFrustum(
        const BoundingFrustumD& frustum,
        std::vector<SpatialCell*>& outVisibleCells
    ) const
    {
        for (const auto& [coord, cell] : m_cells)
        {
            if (cell && frustum.Intersects(cell->GetBounds()))
            {
                outVisibleCells.push_back(cell.get());
            }
        }
    }

    void SpatialGrid::QuerySphere(
        const Vec3D& center,
        double radius,
        std::vector<SpatialCell*>& outCells,
        uint32_t level
    ) const
    {
        for (const auto& [coord, cell] : m_cells)
        {
            if (!cell || coord.level != level)
            {
                continue;
            }

            // Approximate distance from sphere center to cell center
            const double distSq = (cell->GetCenter() - center).LengthSquared();
            const double extentsRadius = cell->GetSize() * 0.86602540378; // Cell bounding radius: halfSize * sqrt(3)
            const double maxDist = radius + extentsRadius;

            if (distSq <= maxDist * maxDist)
            {
                outCells.push_back(cell.get());
            }
        }
    }

    void SpatialGrid::QueryBox(
        const BoundingBoxD& box,
        std::vector<SpatialCell*>& outCells,
        uint32_t level
    ) const
    {
        for (const auto& [coord, cell] : m_cells)
        {
            if (cell && coord.level == level && box.Intersects(cell->GetBounds()))
            {
                outCells.push_back(cell.get());
            }
        }
    }

    void SpatialGrid::UpdateVisibility(
        const Camera& camera,
        std::vector<SpatialCell*>& outVisibleCells
    )
    {
        const BoundingFrustumD frustum = camera.GetFrustumD();
        const Vec3D cameraPosition = camera.GetPosition();

        for (auto& [coord, cell] : m_cells)
        {
            if (!cell)
            {
                continue;
            }

            const bool visible = frustum.Intersects(cell->GetBounds());
            cell->SetVisible(visible);

            const double dist = (cell->GetCenter() - cameraPosition).Length();
            cell->SetDistanceToCamera(dist);

            if (visible)
            {
                outVisibleCells.push_back(cell.get());
            }
        }
    }
}
