// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>

namespace Sandbox3D::Engine
{
    // Lightweight, copyable 64-bit generational slot handle referencing an asset in AssetPool<T>
    template<typename T>
    class AssetHandle final
    {
    public:
        static constexpr uint32_t InvalidIndex = 0xFFFFFFFFu;
        static constexpr uint32_t BitShift32   = 32u;
        static constexpr uint64_t LowMask32    = 0xFFFFFFFFull;

        constexpr AssetHandle() noexcept = default;
        constexpr AssetHandle(uint32_t index, uint32_t generation) noexcept
            : m_index(index)
            , m_generation(generation)
        {
        }

        [[nodiscard]] static constexpr AssetHandle Invalid() noexcept
        {
            return AssetHandle{};
        }

        [[nodiscard]] static constexpr AssetHandle FromPacked(uint64_t packed) noexcept
        {
            const uint32_t index      = static_cast<uint32_t>(packed & LowMask32);
            const uint32_t generation = static_cast<uint32_t>((packed >> BitShift32) & LowMask32);
            return AssetHandle(index, generation);
        }

        [[nodiscard]] constexpr uint32_t Index() const noexcept { return m_index; }
        [[nodiscard]] constexpr uint32_t Generation() const noexcept { return m_generation; }

        [[nodiscard]] constexpr uint64_t Packed() const noexcept
        {
            return (static_cast<uint64_t>(m_generation) << BitShift32) | static_cast<uint64_t>(m_index);
        }

        [[nodiscard]] constexpr bool IsValid() const noexcept
        {
            return m_index != InvalidIndex && m_generation != 0u;
        }

        explicit constexpr operator bool() const noexcept
        {
            return IsValid();
        }

        constexpr auto operator<=>(const AssetHandle&) const noexcept = default;

    private:
        uint32_t m_index{ InvalidIndex };
        uint32_t m_generation{ 0u };
    };

    static_assert(sizeof(AssetHandle<int>) == sizeof(uint64_t), "AssetHandle<T> must be exactly 8 bytes.");
}

template<typename T>
struct std::hash<Sandbox3D::Engine::AssetHandle<T>>
{
    [[nodiscard]] constexpr size_t operator()(const Sandbox3D::Engine::AssetHandle<T>& handle) const noexcept
    {
        return static_cast<size_t>(handle.Packed());
    }
};
