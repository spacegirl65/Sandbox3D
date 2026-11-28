// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "AssetArchive.h"
#include "Maths/MathsCommon.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>

namespace Sandbox3D::Engine
{
    namespace
    {
        [[nodiscard]] constexpr uint32_t ComputeBucketCount(uint32_t entryCount) noexcept
        {
            if (entryCount == 0u)
            {
                return 0u;
            }
            constexpr uint64_t minBuckets = 4ull;
            const uint64_t target = std::max(minBuckets, static_cast<uint64_t>(entryCount) * 2ull);
            return static_cast<uint32_t>(Maths::NextPowerOfTwo(target));
        }

        [[nodiscard]] uint64_t HashBytesFnv1a(uint64_t seed, const void* data, size_t byteCount) noexcept
        {
            const auto* bytes = static_cast<const uint8_t*>(data);
            uint64_t hash = seed;
            for (size_t i = 0; i < byteCount; ++i)
            {
                hash ^= static_cast<uint64_t>(bytes[i]);
                hash *= Detail::Fnv1aPrime64;
            }
            return hash;
        }

        // Computes the 64-bit integrity checksum over the header (with checksum zeroed), hash index, and TOC
        [[nodiscard]] uint64_t ComputeArchiveMetadataChecksum(
            const ArchiveHeader& header,
            std::span<const uint32_t> hashBuckets,
            std::span<const ArchiveTocEntry> tocEntries
        ) noexcept
        {
            ArchiveHeader headerCopy = header;
            headerCopy.archiveChecksum = 0ull;

            uint64_t hash = Detail::Fnv1aOffsetBasis64;
            hash = HashBytesFnv1a(hash, &headerCopy, sizeof(ArchiveHeader));
            if (!hashBuckets.empty())
            {
                hash = HashBytesFnv1a(hash, hashBuckets.data(), hashBuckets.size_bytes());
            }
            if (!tocEntries.empty())
            {
                hash = HashBytesFnv1a(hash, tocEntries.data(), tocEntries.size_bytes());
            }
            return hash;
        }
    }

    std::string FormatArchiveFileName(ArchiveCategory category, uint32_t shardOneBasedIndex, bool isPatch)
    {
        const std::string_view baseName = GetArchiveCategoryBaseName(category);
        if (isPatch)
        {
            return std::format("{}Patch.3da", baseName);
        }
        if (IsArchiveCategorySharded(category))
        {
            const uint32_t clampedShard = std::max(1u, shardOneBasedIndex);
            return std::format("{}{:02}.3da", baseName, clampedShard);
        }
        return std::format("{}.3da", baseName);
    }

    bool ArchiveReader::Open(const std::filesystem::path& archivePath, bool verifyChecksum) noexcept
    {
        Close();

        MappedFile mapped;
        if (!mapped.Open(archivePath) || mapped.Size() < sizeof(ArchiveHeader))
        {
            return false;
        }

        ArchiveHeader header{};
        std::memcpy(&header, mapped.Data(), sizeof(ArchiveHeader));

        if (header.magic[0] != 'S' || header.magic[1] != '3' || header.magic[2] != 'D' || header.magic[3] != 'A')
        {
            return false;
        }

        if (header.version != ArchiveFormatVersion)
        {
            return false;
        }

        const uint64_t fileSize = static_cast<uint64_t>(mapped.Size());

        if (header.entryCount == 0u)
        {
            if (header.bucketCount != 0u)
            {
                return false;
            }
            if (verifyChecksum)
            {
                const uint64_t expected = ComputeArchiveMetadataChecksum(header, {}, {});
                if (header.archiveChecksum != expected)
                {
                    return false;
                }
            }

            m_mappedFile = std::move(mapped);
            m_path       = archivePath;
            m_header     = header;
            m_isOpen     = true;
            return true;
        }

        if (!Maths::IsPowerOfTwo(header.bucketCount) || header.bucketCount < header.entryCount)
        {
            return false;
        }

        const uint64_t hashTableByteSize = static_cast<uint64_t>(header.bucketCount) * sizeof(uint32_t);
        const uint64_t tocByteSize       = static_cast<uint64_t>(header.entryCount) * sizeof(ArchiveTocEntry);

        if (header.hashTableOffset < sizeof(ArchiveHeader) ||
            header.hashTableOffset > fileSize ||
            hashTableByteSize > (fileSize - header.hashTableOffset))
        {
            return false;
        }

        if (header.tocOffset < header.hashTableOffset + hashTableByteSize ||
            header.tocOffset > fileSize ||
            tocByteSize > (fileSize - header.tocOffset))
        {
            return false;
        }

        if (header.payloadOffset < header.tocOffset + tocByteSize || header.payloadOffset > fileSize)
        {
            return false;
        }

        const auto* bucketPtr = reinterpret_cast<const uint32_t*>(mapped.Data() + header.hashTableOffset);
        const auto* tocPtr    = reinterpret_cast<const ArchiveTocEntry*>(mapped.Data() + header.tocOffset);
        const std::span<const uint32_t> buckets(bucketPtr, header.bucketCount);
        const std::span<const ArchiveTocEntry> toc(tocPtr, header.entryCount);

        for (const uint32_t tocIndex : buckets)
        {
            if (tocIndex != ArchiveEmptyBucketSlot && tocIndex >= header.entryCount)
            {
                return false;
            }
        }

        for (const ArchiveTocEntry& entry : toc)
        {
            if (entry.assetId == 0ull ||
                entry.dataOffset < header.payloadOffset ||
                entry.dataOffset > fileSize ||
                entry.dataSize > (fileSize - entry.dataOffset))
            {
                return false;
            }
        }

        if (verifyChecksum)
        {
            const uint64_t expected = ComputeArchiveMetadataChecksum(header, buckets, toc);
            if (header.archiveChecksum != expected)
            {
                return false;
            }
        }

        m_mappedFile = std::move(mapped);
        m_path       = archivePath;
        m_header     = header;
        m_isOpen     = true;
        return true;
    }

    void ArchiveReader::Close() noexcept
    {
        m_mappedFile.Close();
        m_path.clear();
        m_header = ArchiveHeader{};
        m_isOpen = false;
    }

    bool ArchiveReader::Contains(AssetId id) const noexcept
    {
        return Find(id, nullptr).has_value();
    }

    std::optional<std::span<const std::byte>> ArchiveReader::Find(
        AssetId id,
        ArchiveTocEntry* outEntry
    ) const noexcept
    {
        if (!m_isOpen || !id.IsValid() || m_header.entryCount == 0u || m_header.bucketCount == 0u)
        {
            return std::nullopt;
        }

        const auto* bucketPtr = reinterpret_cast<const uint32_t*>(m_mappedFile.Data() + m_header.hashTableOffset);
        const auto* tocPtr    = reinterpret_cast<const ArchiveTocEntry*>(m_mappedFile.Data() + m_header.tocOffset);

        const uint32_t mask = m_header.bucketCount - 1u;
        uint32_t bucket     = static_cast<uint32_t>(id.Value()) & mask;

        for (uint32_t probe = 0u; probe < m_header.bucketCount; ++probe)
        {
            const uint32_t tocIndex = bucketPtr[bucket];
            if (tocIndex == ArchiveEmptyBucketSlot)
            {
                return std::nullopt;
            }

            const ArchiveTocEntry& entry = tocPtr[tocIndex];
            if (entry.assetId == id.Value())
            {
                if (outEntry)
                {
                    *outEntry = entry;
                }
                if (entry.dataSize == 0ull)
                {
                    return std::span<const std::byte>{};
                }
                return m_mappedFile.Slice(
                    static_cast<size_t>(entry.dataOffset),
                    static_cast<size_t>(entry.dataSize)
                );
            }

            bucket = (bucket + 1u) & mask;
        }

        return std::nullopt;
    }

    std::span<const ArchiveTocEntry> ArchiveReader::Entries() const noexcept
    {
        if (!m_isOpen || m_header.entryCount == 0u)
        {
            return {};
        }
        const auto* tocPtr = reinterpret_cast<const ArchiveTocEntry*>(m_mappedFile.Data() + m_header.tocOffset);
        return std::span<const ArchiveTocEntry>(tocPtr, m_header.entryCount);
    }

    void ArchiveWriter::Clear() noexcept
    {
        m_entries.clear();
        m_indexById.clear();
    }

    void ArchiveWriter::AddEntry(AssetId id, std::span<const std::byte> data, uint32_t entryFlags)
    {
        if (!id.IsValid())
        {
            return;
        }

        std::vector<std::byte> copy(data.begin(), data.end());
        if (const auto it = m_indexById.find(id); it != m_indexById.end())
        {
            PendingEntry& existing = m_entries[it->second];
            existing.payload       = std::move(copy);
            existing.entryFlags    = entryFlags;
            return;
        }

        const size_t newIndex = m_entries.size();
        m_entries.push_back(PendingEntry{
            .id         = id,
            .payload    = std::move(copy),
            .entryFlags = entryFlags
        });
        m_indexById[id] = newIndex;
    }

    bool ArchiveWriter::WriteToFile(
        const std::filesystem::path& outputPath,
        ArchiveCategory category,
        uint32_t priority
    ) const
    {
        return WriteEntriesSliceToFile(outputPath, category, priority, m_entries);
    }

    std::vector<std::filesystem::path> ArchiveWriter::WriteCategoryArchives(
        const std::filesystem::path& outputDirectory,
        ArchiveCategory category,
        uint64_t maxShardBytes,
        uint32_t priority
    ) const
    {
        std::error_code ec;
        std::filesystem::create_directories(outputDirectory, ec);

        const bool isPatch   = (priority >= PatchArchivePriority);
        const bool isSharded = IsArchiveCategorySharded(category) && !isPatch;

        std::vector<std::filesystem::path> writtenPaths;

        // Always emit at least one archive file even when the category currently has zero entries
        if (m_entries.empty() || !isSharded)
        {
            const std::filesystem::path outPath = outputDirectory / FormatArchiveFileName(category, 1u, isPatch);
            if (WriteEntriesSliceToFile(outPath, category, priority, m_entries))
            {
                writtenPaths.push_back(outPath);
            }
            return writtenPaths;
        }

        constexpr uint64_t minShardCeiling = 1024ull;
        const uint64_t effectiveMaxBytes   = std::max(minShardCeiling, maxShardBytes);

        uint32_t shardIndex = 1u;
        size_t sliceStart   = 0;

        while (sliceStart < m_entries.size())
        {
            size_t sliceEnd = sliceStart;
            uint64_t accumulatedPayload = 0ull;

            while (sliceEnd < m_entries.size())
            {
                const uint64_t entryAlignedBytes = Maths::AlignUp<uint64_t>(
                    static_cast<uint64_t>(m_entries[sliceEnd].payload.size()),
                    ArchivePayloadAlignment
                );
                const uint64_t estimatedOverhead = sizeof(ArchiveHeader) +
                    static_cast<uint64_t>((sliceEnd - sliceStart + 1u) * (sizeof(ArchiveTocEntry) + sizeof(uint32_t) * 2u)) +
                    ArchivePayloadAlignment;

                if (sliceEnd > sliceStart && (estimatedOverhead + accumulatedPayload + entryAlignedBytes) > effectiveMaxBytes)
                {
                    break;
                }

                accumulatedPayload += entryAlignedBytes;
                ++sliceEnd;
            }

            const std::filesystem::path shardPath = outputDirectory / FormatArchiveFileName(category, shardIndex, false);
            const std::span<const PendingEntry> shardSlice(m_entries.data() + sliceStart, sliceEnd - sliceStart);
            if (!WriteEntriesSliceToFile(shardPath, category, priority, shardSlice))
            {
                return {};
            }

            writtenPaths.push_back(shardPath);
            sliceStart = sliceEnd;
            ++shardIndex;
        }

        return writtenPaths;
    }

    bool ArchiveWriter::WriteEntriesSliceToFile(
        const std::filesystem::path& outputPath,
        ArchiveCategory category,
        uint32_t priority,
        std::span<const PendingEntry> entries
    )
    {
        if (outputPath.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(outputPath.parent_path(), ec);
        }

        std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open())
        {
            return false;
        }

        ArchiveHeader header{};
        header.version    = ArchiveFormatVersion;
        header.category   = static_cast<uint32_t>(category);
        header.priority   = priority;
        header.entryCount = static_cast<uint32_t>(entries.size());

        if (entries.empty())
        {
            header.bucketCount     = 0u;
            header.hashTableOffset = sizeof(ArchiveHeader);
            header.tocOffset       = sizeof(ArchiveHeader);
            header.payloadOffset   = sizeof(ArchiveHeader);
            header.archiveChecksum = ComputeArchiveMetadataChecksum(header, {}, {});

            out.write(reinterpret_cast<const char*>(&header), sizeof(ArchiveHeader));
            return out.good();
        }

        const uint32_t bucketCount = ComputeBucketCount(header.entryCount);
        header.bucketCount         = bucketCount;
        header.hashTableOffset     = sizeof(ArchiveHeader);
        header.tocOffset           = header.hashTableOffset + static_cast<uint64_t>(bucketCount) * sizeof(uint32_t);
        const uint64_t tocEnd      = header.tocOffset + static_cast<uint64_t>(header.entryCount) * sizeof(ArchiveTocEntry);
        header.payloadOffset       = Maths::AlignUp<uint64_t>(tocEnd, ArchivePayloadAlignment);

        std::vector<uint32_t> hashBuckets(bucketCount, ArchiveEmptyBucketSlot);
        std::vector<ArchiveTocEntry> tocEntries(header.entryCount);

        const uint32_t mask    = bucketCount - 1u;
        uint64_t currentOffset = header.payloadOffset;

        for (uint32_t i = 0u; i < header.entryCount; ++i)
        {
            const PendingEntry& pending = entries[i];
            currentOffset = Maths::AlignUp<uint64_t>(currentOffset, ArchivePayloadAlignment);

            tocEntries[i] = ArchiveTocEntry{
                .assetId    = pending.id.Value(),
                .dataOffset = currentOffset,
                .dataSize   = static_cast<uint64_t>(pending.payload.size()),
                .category   = static_cast<uint32_t>(category),
                .entryFlags = pending.entryFlags
            };

            uint32_t bucket = static_cast<uint32_t>(pending.id.Value()) & mask;
            while (hashBuckets[bucket] != ArchiveEmptyBucketSlot)
            {
                bucket = (bucket + 1u) & mask;
            }
            hashBuckets[bucket] = i;

            currentOffset += static_cast<uint64_t>(pending.payload.size());
        }

        header.archiveChecksum = ComputeArchiveMetadataChecksum(header, hashBuckets, tocEntries);

        out.write(reinterpret_cast<const char*>(&header), sizeof(ArchiveHeader));
        out.write(reinterpret_cast<const char*>(hashBuckets.data()), static_cast<std::streamsize>(hashBuckets.size() * sizeof(uint32_t)));
        out.write(reinterpret_cast<const char*>(tocEntries.data()), static_cast<std::streamsize>(tocEntries.size() * sizeof(ArchiveTocEntry)));

        constexpr std::byte zeroPadByte{ 0 };
        uint64_t writeCursor = tocEnd;
        const auto writeZeroPaddingTo = [&](uint64_t targetOffset)
        {
            while (writeCursor < targetOffset)
            {
                out.write(reinterpret_cast<const char*>(&zeroPadByte), 1);
                ++writeCursor;
            }
        };

        writeZeroPaddingTo(header.payloadOffset);

        for (uint32_t i = 0u; i < header.entryCount; ++i)
        {
            writeZeroPaddingTo(tocEntries[i].dataOffset);
            const auto& payload = entries[i].payload;
            if (!payload.empty())
            {
                out.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
                writeCursor += static_cast<uint64_t>(payload.size());
            }
        }

        return out.good();
    }

    bool ArchiveMountTable::MountArchive(const std::filesystem::path& archivePath, bool verifyChecksum)
    {
        ArchiveReader reader;
        if (!reader.Open(archivePath, verifyChecksum))
        {
            return false;
        }

        const size_t archiveIndex = m_archives.size();
        const uint32_t priority   = reader.GetPriority();
        const auto entries        = reader.Entries();

        for (uint32_t tocIndex = 0u; tocIndex < static_cast<uint32_t>(entries.size()); ++tocIndex)
        {
            const AssetId id(entries[tocIndex].assetId);
            const auto existingIt = m_directory.find(id);
            if (existingIt == m_directory.end() || priority >= existingIt->second.priority)
            {
                m_directory[id] = ResolvedEntryRef{
                    .archiveIndex = archiveIndex,
                    .tocIndex     = tocIndex,
                    .priority     = priority
                };
            }
        }

        m_archives.push_back(std::move(reader));
        return true;
    }

    size_t ArchiveMountTable::MountDirectory(const std::filesystem::path& directoryPath, bool verifyChecksum)
    {
        std::error_code ec;
        if (!std::filesystem::exists(directoryPath, ec) || !std::filesystem::is_directory(directoryPath, ec))
        {
            return 0;
        }

        std::vector<std::filesystem::path> archiveFiles;
        for (const auto& dirEntry : std::filesystem::directory_iterator(directoryPath, ec))
        {
            if (!dirEntry.is_regular_file(ec))
            {
                continue;
            }
            const std::string ext = dirEntry.path().extension().string();
            if (Detail::EqualsIgnoreCase(ext, ".3da"))
            {
                archiveFiles.push_back(dirEntry.path());
            }
        }

        // Sort deterministically by filename before mounting so numbered shards mount in ascending order
        std::sort(archiveFiles.begin(), archiveFiles.end());

        size_t mountedCount = 0;
        for (const auto& archivePath : archiveFiles)
        {
            if (MountArchive(archivePath, verifyChecksum))
            {
                ++mountedCount;
            }
        }
        return mountedCount;
    }

    void ArchiveMountTable::UnmountAll() noexcept
    {
        m_directory.clear();
        m_archives.clear();
    }

    bool ArchiveMountTable::Contains(AssetId id) const noexcept
    {
        return id.IsValid() && m_directory.contains(id);
    }

    std::optional<std::span<const std::byte>> ArchiveMountTable::Find(
        AssetId id,
        ArchiveTocEntry* outEntry
    ) const noexcept
    {
        if (!id.IsValid())
        {
            return std::nullopt;
        }

        const auto it = m_directory.find(id);
        if (it == m_directory.end())
        {
            return std::nullopt;
        }

        const ArchiveReader& reader = m_archives[it->second.archiveIndex];
        const auto entries          = reader.Entries();
        if (it->second.tocIndex >= entries.size())
        {
            return std::nullopt;
        }

        const ArchiveTocEntry& tocEntry = entries[it->second.tocIndex];
        if (outEntry)
        {
            *outEntry = tocEntry;
        }

        return reader.Find(id, nullptr);
    }
}
