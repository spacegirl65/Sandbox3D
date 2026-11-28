// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AssetHandle.h"
#include "AssetId.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Sandbox3D::Engine
{
    // Tracks the residency state of an AssetPool slot
    enum class AssetState : uint8_t
    {
        Empty  = 0,
        Loaded = 1,
        Failed = 2
    };

    // Contiguous move-only arena providing O(1) generational handle lookup and in-place hot-reload replacement
    template<typename T>
        requires std::movable<T>
    class AssetPool final
    {
    public:
        AssetPool() = default;
        ~AssetPool() = default;

        AssetPool(const AssetPool&) = delete;
        AssetPool& operator=(const AssetPool&) = delete;
        AssetPool(AssetPool&&) noexcept = default;
        AssetPool& operator=(AssetPool&&) noexcept = default;

        // Inserts a new asset (or replaces an existing entry sharing the same AssetId) and returns its handle
        AssetHandle<T> Insert(AssetId id, T&& value, std::string canonicalPath = {})
        {
            if (id.IsValid())
            {
                if (const auto existingIt = m_idToHandle.find(id); existingIt != m_idToHandle.end())
                {
                    const AssetHandle<T> existingHandle = existingIt->second;
                    ReplaceInPlace(existingHandle, std::move(value));
                    if (!canonicalPath.empty() && existingHandle.Index() < m_slots.size())
                    {
                        m_slots[existingHandle.Index()].canonicalPath = std::move(canonicalPath);
                    }
                    return existingHandle;
                }
            }

            uint32_t slotIndex = 0;
            if (!m_freeIndices.empty())
            {
                slotIndex = m_freeIndices.back();
                m_freeIndices.pop_back();
            }
            else
            {
                slotIndex = static_cast<uint32_t>(m_slots.size());
                m_slots.emplace_back();
            }

            Slot& slot         = m_slots[slotIndex];
            slot.id            = id;
            slot.canonicalPath = std::move(canonicalPath);
            slot.state         = AssetState::Loaded;
            slot.value.emplace(std::move(value));
            if (slot.generation == 0u)
            {
                slot.generation = InitialGeneration;
            }

            ++m_activeCount;

            const AssetHandle<T> handle(slotIndex, slot.generation);
            if (id.IsValid())
            {
                m_idToHandle[id] = handle;
            }
            return handle;
        }

        // Replaces an asset in-place at the same index and generation, returning the displaced instance for safe retirement
        std::optional<T> ReplaceInPlace(AssetHandle<T> handle, T&& updatedValue) noexcept
        {
            if (!IsHandleAlive(handle))
            {
                return std::nullopt;
            }

            Slot& slot = m_slots[handle.Index()];
            std::optional<T> displaced = std::move(slot.value);
            slot.value.emplace(std::move(updatedValue));
            slot.state = AssetState::Loaded;
            return displaced;
        }

        // Removes an asset from the pool, bumping its slot generation to invalidate existing handles and returning the removed instance
        std::optional<T> Remove(AssetHandle<T> handle)
        {
            if (!IsHandleAlive(handle))
            {
                return std::nullopt;
            }

            Slot& slot = m_slots[handle.Index()];
            if (slot.id.IsValid())
            {
                m_idToHandle.erase(slot.id);
            }

            std::optional<T> removed = std::move(slot.value);
            slot.value.reset();
            slot.id = AssetId{};
            slot.canonicalPath.clear();
            slot.state = AssetState::Empty;

            ++slot.generation;
            if (slot.generation == 0u)
            {
                slot.generation = InitialGeneration;
            }

            m_freeIndices.push_back(handle.Index());
            --m_activeCount;
            return removed;
        }

        [[nodiscard]] T* TryGet(AssetHandle<T> handle) noexcept
        {
            if (!IsHandleAlive(handle))
            {
                return nullptr;
            }
            return std::addressof(*m_slots[handle.Index()].value);
        }

        [[nodiscard]] const T* TryGet(AssetHandle<T> handle) const noexcept
        {
            if (!IsHandleAlive(handle))
            {
                return nullptr;
            }
            return std::addressof(*m_slots[handle.Index()].value);
        }

        [[nodiscard]] bool Contains(AssetHandle<T> handle) const noexcept
        {
            return IsHandleAlive(handle);
        }

        [[nodiscard]] AssetHandle<T> FindHandle(AssetId id) const noexcept
        {
            if (!id.IsValid())
            {
                return AssetHandle<T>::Invalid();
            }
            const auto it = m_idToHandle.find(id);
            return (it != m_idToHandle.end()) ? it->second : AssetHandle<T>::Invalid();
        }

        [[nodiscard]] AssetHandle<T> FindByPath(std::string_view path) const noexcept
        {
            return FindHandle(AssetId::FromPath(path));
        }

        [[nodiscard]] AssetId GetId(AssetHandle<T> handle) const noexcept
        {
            return IsHandleAlive(handle) ? m_slots[handle.Index()].id : AssetId{};
        }

        [[nodiscard]] std::string_view GetPath(AssetHandle<T> handle) const noexcept
        {
            return IsHandleAlive(handle) ? std::string_view(m_slots[handle.Index()].canonicalPath) : std::string_view{};
        }

        [[nodiscard]] size_t ActiveCount() const noexcept { return m_activeCount; }
        [[nodiscard]] size_t Capacity() const noexcept { return m_slots.size(); }

        void Clear() noexcept
        {
            m_slots.clear();
            m_freeIndices.clear();
            m_idToHandle.clear();
            m_activeCount = 0;
        }

        // Iterates over every active loaded slot in pool order
        template<typename Fn>
        void ForEachLoaded(Fn&& visitor) const
        {
            for (uint32_t i = 0; i < static_cast<uint32_t>(m_slots.size()); ++i)
            {
                const Slot& slot = m_slots[i];
                if (slot.state == AssetState::Loaded && slot.value.has_value())
                {
                    visitor(AssetHandle<T>(i, slot.generation), slot.id, std::string_view(slot.canonicalPath), *slot.value);
                }
            }
        }

    private:
        static constexpr uint32_t InitialGeneration = 1u;

        struct Slot
        {
            std::optional<T> value;
            AssetId          id{};
            std::string      canonicalPath;
            uint32_t         generation{ InitialGeneration };
            AssetState       state{ AssetState::Empty };
        };

        [[nodiscard]] bool IsHandleAlive(AssetHandle<T> handle) const noexcept
        {
            if (!handle.IsValid() || handle.Index() >= m_slots.size())
            {
                return false;
            }
            const Slot& slot = m_slots[handle.Index()];
            return slot.generation == handle.Generation() &&
                   slot.state == AssetState::Loaded &&
                   slot.value.has_value();
        }

        std::vector<Slot>                           m_slots;
        std::vector<uint32_t>                       m_freeIndices;
        std::unordered_map<AssetId, AssetHandle<T>> m_idToHandle;
        size_t                                      m_activeCount{ 0 };
    };
}
