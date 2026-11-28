// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <cstddef>
#include <filesystem>
#include <span>

namespace Sandbox3D::Engine
{
    // Move-only RAII wrapper around Win32 read-only memory-mapped file views for zero-copy asset loading
    class MappedFile final
    {
    public:
        MappedFile() noexcept = default;
        explicit MappedFile(const std::filesystem::path& filePath) noexcept;
        ~MappedFile() noexcept;

        MappedFile(const MappedFile&) = delete;
        MappedFile& operator=(const MappedFile&) = delete;

        MappedFile(MappedFile&& other) noexcept;
        MappedFile& operator=(MappedFile&& other) noexcept;

        // Opens and maps the specified file into virtual memory as a read-only byte view
        [[nodiscard]] bool Open(const std::filesystem::path& filePath) noexcept;

        // Unmaps any active view and releases underlying Win32 handles
        void Close() noexcept;

        [[nodiscard]] bool IsOpen() const noexcept { return m_isOpen; }
        explicit operator bool() const noexcept { return m_isOpen; }

        [[nodiscard]] size_t Size() const noexcept { return m_size; }
        [[nodiscard]] bool IsEmpty() const noexcept { return m_size == 0; }
        [[nodiscard]] const std::byte* Data() const noexcept { return m_mappedView; }

        [[nodiscard]] std::span<const std::byte> Bytes() const noexcept
        {
            return (m_mappedView && m_size > 0)
                ? std::span<const std::byte>(m_mappedView, m_size)
                : std::span<const std::byte>{};
        }

        // Returns a bounds-checked sub-view into the mapped region, or an empty span if out of range
        [[nodiscard]] std::span<const std::byte> Slice(size_t offset, size_t length) const noexcept
        {
            if (!m_isOpen || offset > m_size || length > (m_size - offset))
            {
                return {};
            }
            if (length == 0 || !m_mappedView)
            {
                return {};
            }
            return std::span<const std::byte>(m_mappedView + offset, length);
        }

    private:
        void*            m_fileHandle{ nullptr };
        void*            m_mappingHandle{ nullptr };
        const std::byte* m_mappedView{ nullptr };
        size_t           m_size{ 0 };
        bool             m_isOpen{ false };
    };
}
