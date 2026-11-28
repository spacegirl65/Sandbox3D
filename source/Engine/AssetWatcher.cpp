// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "AssetWatcher.h"
#include "AssetId.h"

#include <windows.h>

#include <array>
#include <cstddef>

namespace Sandbox3D::Engine
{
    namespace
    {
        constexpr DWORD NotificationBufferBytes = 64u * 1024u;
        constexpr DWORD DirectoryNotifyFilter =
            FILE_NOTIFY_CHANGE_FILE_NAME |
            FILE_NOTIFY_CHANGE_DIR_NAME |
            FILE_NOTIFY_CHANGE_LAST_WRITE |
            FILE_NOTIFY_CHANGE_SIZE;
    }

    struct AssetWatcher::DirectoryWatchSlot
    {
        std::filesystem::path                            rootPath;
        std::string                                      logicalPrefix;
        HANDLE                                           directoryHandle{ INVALID_HANDLE_VALUE };
        HANDLE                                           eventHandle{ nullptr };
        OVERLAPPED                                       overlapped{};
        bool                                             ioPending{ false };
        alignas(DWORD) std::array<std::byte, NotificationBufferBytes> buffer{};
    };

    AssetWatcher::AssetWatcher() = default;

    AssetWatcher::~AssetWatcher() noexcept
    {
        Stop();
    }

    AssetWatcher::AssetWatcher(AssetWatcher&&) noexcept = default;
    AssetWatcher& AssetWatcher::operator=(AssetWatcher&&) noexcept = default;

    bool AssetWatcher::WatchDirectory(const std::filesystem::path& directoryPath, std::string_view logicalPrefix)
    {
        std::error_code ec;
        if (directoryPath.empty() || !std::filesystem::exists(directoryPath, ec) || !std::filesystem::is_directory(directoryPath, ec))
        {
            return false;
        }

        const std::filesystem::path absPath = std::filesystem::weakly_canonical(directoryPath, ec);
        const std::filesystem::path targetPath = ec ? directoryPath : absPath;

        HANDLE dirHandle = CreateFileW(
            targetPath.c_str(),
            FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
            nullptr
        );
        if (dirHandle == INVALID_HANDLE_VALUE)
        {
            return false;
        }

        HANDLE evtHandle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!evtHandle)
        {
            CloseHandle(dirHandle);
            return false;
        }

        auto slot             = std::make_unique<DirectoryWatchSlot>();
        slot->rootPath        = targetPath;
        slot->logicalPrefix   = std::string(logicalPrefix);
        slot->directoryHandle = dirHandle;
        slot->eventHandle     = evtHandle;

        if (!ArmWatchSlot(*slot))
        {
            CloseHandle(slot->eventHandle);
            CloseHandle(slot->directoryHandle);
            return false;
        }

        m_slots.push_back(std::move(slot));
        return true;
    }

    void AssetWatcher::Stop() noexcept
    {
        for (auto& slot : m_slots)
        {
            if (!slot)
            {
                continue;
            }

            if (slot->directoryHandle != INVALID_HANDLE_VALUE)
            {
                if (slot->ioPending)
                {
                    (void)CancelIoEx(slot->directoryHandle, &slot->overlapped);
                    DWORD transferred = 0;
                    (void)GetOverlappedResult(slot->directoryHandle, &slot->overlapped, &transferred, TRUE);
                    slot->ioPending = false;
                }
                CloseHandle(slot->directoryHandle);
                slot->directoryHandle = INVALID_HANDLE_VALUE;
            }

            if (slot->eventHandle)
            {
                CloseHandle(slot->eventHandle);
                slot->eventHandle = nullptr;
            }
        }

        m_slots.clear();
        m_pendingEvents.clear();
    }

    bool AssetWatcher::IsWatching() const noexcept
    {
        return !m_slots.empty();
    }

    bool AssetWatcher::ArmWatchSlot(DirectoryWatchSlot& slot) noexcept
    {
        if (slot.directoryHandle == INVALID_HANDLE_VALUE || !slot.eventHandle)
        {
            return false;
        }

        (void)ResetEvent(slot.eventHandle);
        slot.overlapped        = OVERLAPPED{};
        slot.overlapped.hEvent = slot.eventHandle;

        const BOOL ok = ReadDirectoryChangesW(
            slot.directoryHandle,
            slot.buffer.data(),
            static_cast<DWORD>(slot.buffer.size()),
            TRUE,
            DirectoryNotifyFilter,
            nullptr,
            &slot.overlapped,
            nullptr
        );

        if (!ok && GetLastError() != ERROR_IO_PENDING)
        {
            slot.ioPending = false;
            return false;
        }

        slot.ioPending = true;
        return true;
    }

    void AssetWatcher::DrainWatchSlot(DirectoryWatchSlot& slot, std::chrono::steady_clock::time_point now)
    {
        while (slot.ioPending)
        {
            const DWORD waitResult = WaitForSingleObject(slot.eventHandle, 0);
            if (waitResult != WAIT_OBJECT_0)
            {
                return;
            }

            DWORD bytesReturned = 0;
            const BOOL ok = GetOverlappedResult(slot.directoryHandle, &slot.overlapped, &bytesReturned, FALSE);
            slot.ioPending = false;

            if (ok && bytesReturned >= sizeof(FILE_NOTIFY_INFORMATION))
            {
                size_t byteOffset = 0;
                while (byteOffset + offsetof(FILE_NOTIFY_INFORMATION, FileName) <= bytesReturned)
                {
                    const auto* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(slot.buffer.data() + byteOffset);
                    const size_t charCount = info->FileNameLength / sizeof(WCHAR);
                    if (charCount > 0)
                    {
                        const std::wstring relWide(info->FileName, charCount);
                        const std::filesystem::path relPath(relWide);
                        const std::filesystem::path fullDiskPath = slot.rootPath / relPath;

                        WatchedFileAction action = WatchedFileAction::Modified;
                        switch (info->Action)
                        {
                        case FILE_ACTION_ADDED:
                            action = WatchedFileAction::Added;
                            break;
                        case FILE_ACTION_REMOVED:
                            action = WatchedFileAction::Removed;
                            break;
                        case FILE_ACTION_RENAMED_OLD_NAME:
                        case FILE_ACTION_RENAMED_NEW_NAME:
                            action = WatchedFileAction::Renamed;
                            break;
                        case FILE_ACTION_MODIFIED:
                        default:
                            action = WatchedFileAction::Modified;
                            break;
                        }

                        const std::string key = CanonicaliseAssetPath(fullDiskPath.generic_string());
                        auto it = m_pendingEvents.find(key);
                        if (it == m_pendingEvents.end())
                        {
                            m_pendingEvents.emplace(key, PendingEventRecord{
                                .event = WatchedFileEvent{
                                    .diskPath      = fullDiskPath,
                                    .logicalPrefix = slot.logicalPrefix,
                                    .relativePath  = relPath,
                                    .action        = action
                                },
                                .lastUpdated = now
                            });
                        }
                        else
                        {
                            // Preserve structural Added/Removed/Renamed actions if followed by trailing Modified timestamps
                            if (action != WatchedFileAction::Modified)
                            {
                                it->second.event.action = action;
                            }
                            it->second.lastUpdated = now;
                        }
                    }

                    if (info->NextEntryOffset == 0)
                    {
                        break;
                    }
                    byteOffset += info->NextEntryOffset;
                }
            }

            (void)ArmWatchSlot(slot);
        }
    }

    std::vector<WatchedFileEvent> AssetWatcher::PollChanges(std::chrono::milliseconds settleDelay)
    {
        const auto now = std::chrono::steady_clock::now();
        for (auto& slot : m_slots)
        {
            if (slot)
            {
                DrainWatchSlot(*slot, now);
            }
        }

        std::vector<WatchedFileEvent> settled;
        for (auto it = m_pendingEvents.begin(); it != m_pendingEvents.end();)
        {
            if ((now - it->second.lastUpdated) >= settleDelay)
            {
                settled.push_back(std::move(it->second.event));
                it = m_pendingEvents.erase(it);
            }
            else
            {
                ++it;
            }
        }

        return settled;
    }
}
