// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "MappedFile.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <utility>

namespace Sandbox3D::Engine
{
    MappedFile::MappedFile(const std::filesystem::path& filePath) noexcept
    {
        (void)Open(filePath);
    }

    MappedFile::~MappedFile() noexcept
    {
        Close();
    }

    MappedFile::MappedFile(MappedFile&& other) noexcept
        : m_fileHandle(std::exchange(other.m_fileHandle, nullptr))
        , m_mappingHandle(std::exchange(other.m_mappingHandle, nullptr))
        , m_mappedView(std::exchange(other.m_mappedView, nullptr))
        , m_size(std::exchange(other.m_size, 0))
        , m_isOpen(std::exchange(other.m_isOpen, false))
    {
    }

    MappedFile& MappedFile::operator=(MappedFile&& other) noexcept
    {
        if (this != &other)
        {
            Close();
            m_fileHandle    = std::exchange(other.m_fileHandle, nullptr);
            m_mappingHandle = std::exchange(other.m_mappingHandle, nullptr);
            m_mappedView    = std::exchange(other.m_mappedView, nullptr);
            m_size          = std::exchange(other.m_size, 0);
            m_isOpen        = std::exchange(other.m_isOpen, false);
        }
        return *this;
    }

    bool MappedFile::Open(const std::filesystem::path& filePath) noexcept
    {
        Close();

        if (filePath.empty())
        {
            return false;
        }

        constexpr DWORD shareMode = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        HANDLE fileHandle = CreateFileW(
            filePath.c_str(),
            GENERIC_READ,
            shareMode,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS,
            nullptr
        );

        if (fileHandle == INVALID_HANDLE_VALUE)
        {
            return false;
        }

        LARGE_INTEGER fileSize{};
        if (!GetFileSizeEx(fileHandle, &fileSize) || fileSize.QuadPart < 0)
        {
            CloseHandle(fileHandle);
            return false;
        }

        if (fileSize.QuadPart == 0)
        {
            CloseHandle(fileHandle);
            m_size   = 0;
            m_isOpen = true;
            return true;
        }

        HANDLE mappingHandle = CreateFileMappingW(
            fileHandle,
            nullptr,
            PAGE_READONLY,
            0,
            0,
            nullptr
        );

        if (!mappingHandle)
        {
            CloseHandle(fileHandle);
            return false;
        }

        const void* mappedPtr = MapViewOfFile(
            mappingHandle,
            FILE_MAP_READ,
            0,
            0,
            0
        );

        if (!mappedPtr)
        {
            CloseHandle(mappingHandle);
            CloseHandle(fileHandle);
            return false;
        }

        m_fileHandle    = fileHandle;
        m_mappingHandle = mappingHandle;
        m_mappedView    = static_cast<const std::byte*>(mappedPtr);
        m_size          = static_cast<size_t>(fileSize.QuadPart);
        m_isOpen        = true;
        return true;
    }

    void MappedFile::Close() noexcept
    {
        if (m_mappedView)
        {
            UnmapViewOfFile(m_mappedView);
            m_mappedView = nullptr;
        }

        if (m_mappingHandle)
        {
            CloseHandle(static_cast<HANDLE>(m_mappingHandle));
            m_mappingHandle = nullptr;
        }

        if (m_fileHandle && m_fileHandle != INVALID_HANDLE_VALUE)
        {
            CloseHandle(static_cast<HANDLE>(m_fileHandle));
            m_fileHandle = nullptr;
        }

        m_size   = 0;
        m_isOpen = false;
    }
}
