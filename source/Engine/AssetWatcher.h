// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Sandbox3D::Engine
{
    enum class WatchedFileAction : uint8_t
    {
        Added,
        Modified,
        Removed,
        Renamed
    };

    struct WatchedFileEvent
    {
        std::filesystem::path diskPath;
        std::string           logicalPrefix;
        std::filesystem::path relativePath;
        WatchedFileAction     action{ WatchedFileAction::Modified };
    };

    // Non-blocking Win32 overlapped ReadDirectoryChangesW directory watcher with write-settle debouncing
    class AssetWatcher final
    {
    public:
        static constexpr auto DefaultSettleDelay = std::chrono::milliseconds(120);

        AssetWatcher();
        ~AssetWatcher() noexcept;

        AssetWatcher(const AssetWatcher&) = delete;
        AssetWatcher& operator=(const AssetWatcher&) = delete;
        AssetWatcher(AssetWatcher&&) noexcept;
        AssetWatcher& operator=(AssetWatcher&&) noexcept;

        // Registers a root directory for recursive overlapped change notifications
        bool WatchDirectory(const std::filesystem::path& directoryPath, std::string_view logicalPrefix = {});

        // Cancels all active kernel directory watches and releases handles
        void Stop() noexcept;

        [[nodiscard]] bool IsWatching() const noexcept;

        // Polls completed OS notifications without blocking and emits settled file events
        [[nodiscard]] std::vector<WatchedFileEvent> PollChanges(
            std::chrono::milliseconds settleDelay = DefaultSettleDelay
        );

    private:
        struct DirectoryWatchSlot;

        struct PendingEventRecord
        {
            WatchedFileEvent                          event;
            std::chrono::steady_clock::time_point     lastUpdated{};
        };

        bool ArmWatchSlot(DirectoryWatchSlot& slot) noexcept;
        void DrainWatchSlot(DirectoryWatchSlot& slot, std::chrono::steady_clock::time_point now);

    private:
        std::vector<std::unique_ptr<DirectoryWatchSlot>> m_slots;
        std::unordered_map<std::string, PendingEventRecord> m_pendingEvents;
    };
}
