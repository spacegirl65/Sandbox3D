// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "AssetId.h"
#include "MappedFile.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace Sandbox3D::Engine
{
    inline constexpr uint32_t ArchiveFormatVersion     = 1u;
    inline constexpr size_t   ArchivePayloadAlignment  = 64u;
    inline constexpr uint32_t ArchiveEmptyBucketSlot   = 0xFFFFFFFFu;
    inline constexpr uint32_t BaseArchivePriority      = 0u;
    inline constexpr uint32_t PatchArchivePriority     = 100u;
    inline constexpr uint64_t DefaultMaxArchiveShardBytes = 4ull * 1024ull * 1024ull * 1024ull;

#pragma pack(push, 1)
    // Fixed 64-byte header written at offset 0 of every .3da distribution archive
    struct ArchiveHeader
    {
        char     magic[4]{ 'S', '3', 'D', 'A' };
        uint32_t version{ ArchiveFormatVersion };
        uint32_t category{ 0u };
        uint32_t priority{ BaseArchivePriority };
        uint32_t entryCount{ 0u };
        uint32_t bucketCount{ 0u };
        uint64_t hashTableOffset{ 0ull };
        uint64_t tocOffset{ 0ull };
        uint64_t payloadOffset{ 0ull };
        uint64_t archiveChecksum{ 0ull };
        uint8_t  reserved[8]{};
    };

    // Fixed 32-byte Table of Contents record describing a single packed asset blob
    struct ArchiveTocEntry
    {
        uint64_t assetId{ 0ull };
        uint64_t dataOffset{ 0ull };
        uint64_t dataSize{ 0ull };
        uint32_t category{ 0u };
        uint32_t entryFlags{ 0u };
    };
#pragma pack(pop)

    static_assert(sizeof(ArchiveHeader) == 64, "ArchiveHeader must be exactly 64 bytes.");
    static_assert(sizeof(ArchiveTocEntry) == 32, "ArchiveTocEntry must be exactly 32 bytes.");

    // Formats the canonical .3da filename for a category, 1-based shard index, and patch flag
    [[nodiscard]] std::string FormatArchiveFileName(
        ArchiveCategory category,
        uint32_t shardOneBasedIndex = 1u,
        bool isPatch = false
    );

    // Zero-copy memory-mapped reader for a single .3da archive container
    class ArchiveReader final
    {
    public:
        ArchiveReader() noexcept = default;
        ~ArchiveReader() noexcept = default;

        ArchiveReader(const ArchiveReader&) = delete;
        ArchiveReader& operator=(const ArchiveReader&) = delete;
        ArchiveReader(ArchiveReader&&) noexcept = default;
        ArchiveReader& operator=(ArchiveReader&&) noexcept = default;

        // Maps and validates a .3da archive from disc
        [[nodiscard]] bool Open(const std::filesystem::path& archivePath, bool verifyChecksum = true) noexcept;
        void Close() noexcept;

        [[nodiscard]] bool IsOpen() const noexcept { return m_isOpen; }
        explicit operator bool() const noexcept { return m_isOpen; }

        [[nodiscard]] const ArchiveHeader& GetHeader() const noexcept { return m_header; }
        [[nodiscard]] ArchiveCategory GetCategory() const noexcept { return static_cast<ArchiveCategory>(m_header.category); }
        [[nodiscard]] uint32_t GetPriority() const noexcept { return m_header.priority; }
        [[nodiscard]] uint32_t GetEntryCount() const noexcept { return m_header.entryCount; }
        [[nodiscard]] const std::filesystem::path& GetPath() const noexcept { return m_path; }

        // Performs an O(1) open-addressed lookup into the mapped archive view
        [[nodiscard]] bool Contains(AssetId id) const noexcept;
        [[nodiscard]] std::optional<std::span<const std::byte>> Find(
            AssetId id,
            ArchiveTocEntry* outEntry = nullptr
        ) const noexcept;

        [[nodiscard]] std::span<const ArchiveTocEntry> Entries() const noexcept;

    private:
        MappedFile            m_mappedFile;
        std::filesystem::path m_path;
        ArchiveHeader         m_header{};
        bool                  m_isOpen{ false };
    };

    // Builds single-file or automatically sharded .3da binary archives with 64-byte aligned payloads
    class ArchiveWriter final
    {
    public:
        ArchiveWriter() = default;
        ~ArchiveWriter() = default;

        void Clear() noexcept;
        [[nodiscard]] size_t EntryCount() const noexcept { return m_entries.size(); }

        // Adds or replaces an asset payload to be packed into the output archive(s)
        void AddEntry(AssetId id, std::span<const std::byte> data, uint32_t entryFlags = 0u);

        // Writes all staged entries (including valid 0-entry archives) to a single .3da file
        [[nodiscard]] bool WriteToFile(
            const std::filesystem::path& outputPath,
            ArchiveCategory category,
            uint32_t priority = BaseArchivePriority
        ) const;

        // Emits category .3da archive(s) into outputDirectory, splitting sharded categories at maxShardBytes
        // and always emitting at least one archive file even when EntryCount() == 0
        [[nodiscard]] std::vector<std::filesystem::path> WriteCategoryArchives(
            const std::filesystem::path& outputDirectory,
            ArchiveCategory category,
            uint64_t maxShardBytes = DefaultMaxArchiveShardBytes,
            uint32_t priority = BaseArchivePriority
        ) const;

    private:
        struct PendingEntry
        {
            AssetId                id;
            std::vector<std::byte> payload;
            uint32_t               entryFlags{ 0u };
        };

        [[nodiscard]] static bool WriteEntriesSliceToFile(
            const std::filesystem::path& outputPath,
            ArchiveCategory category,
            uint32_t priority,
            std::span<const PendingEntry> entries
        );

        std::vector<PendingEntry>          m_entries;
        std::unordered_map<AssetId, size_t> m_indexById;
    };

    // Coordinates O(1) resolution across multiple mounted .3da shards and higher-priority *Patch.3da overlays
    class ArchiveMountTable final
    {
    public:
        ArchiveMountTable() = default;
        ~ArchiveMountTable() = default;

        ArchiveMountTable(const ArchiveMountTable&) = delete;
        ArchiveMountTable& operator=(const ArchiveMountTable&) = delete;
        ArchiveMountTable(ArchiveMountTable&&) noexcept = default;
        ArchiveMountTable& operator=(ArchiveMountTable&&) noexcept = default;

        // Mounts a single .3da archive and merges its TOC entries according to archive priority
        [[nodiscard]] bool MountArchive(const std::filesystem::path& archivePath, bool verifyChecksum = true);

        // Scans a directory and mounts every valid .3da file found, returning the count of mounted archives
        size_t MountDirectory(const std::filesystem::path& directoryPath, bool verifyChecksum = true);

        void UnmountAll() noexcept;

        [[nodiscard]] size_t MountedArchiveCount() const noexcept { return m_archives.size(); }
        [[nodiscard]] size_t IndexedAssetCount() const noexcept { return m_directory.size(); }

        [[nodiscard]] bool Contains(AssetId id) const noexcept;
        [[nodiscard]] std::optional<std::span<const std::byte>> Find(
            AssetId id,
            ArchiveTocEntry* outEntry = nullptr
        ) const noexcept;

    private:
        struct ResolvedEntryRef
        {
            size_t   archiveIndex{ 0 };
            uint32_t tocIndex{ 0 };
            uint32_t priority{ 0 };
        };

        std::vector<ArchiveReader>                     m_archives;
        std::unordered_map<AssetId, ResolvedEntryRef>  m_directory;
    };
}
