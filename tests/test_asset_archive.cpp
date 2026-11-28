// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/AssetArchive.h"
#include "Maths/MathsCommon.h"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <vector>

using namespace Sandbox3D::Engine;

static_assert(!Sandbox3D::Maths::IsPowerOfTwo(0u));
static_assert(Sandbox3D::Maths::IsPowerOfTwo(1u));
static_assert(Sandbox3D::Maths::IsPowerOfTwo(64u));
static_assert(!Sandbox3D::Maths::IsPowerOfTwo(65u));
static_assert(Sandbox3D::Maths::NextPowerOfTwo(5u) == 8u);
static_assert(Sandbox3D::Maths::AlignUp<uint64_t>(65ull, 64ull) == 128ull);

namespace
{
    [[nodiscard]] std::span<const std::byte> AsByteSpan(std::string_view text) noexcept
    {
        return std::span<const std::byte>(reinterpret_cast<const std::byte*>(text.data()), text.size());
    }

    [[nodiscard]] std::string_view AsStringView(std::span<const std::byte> bytes) noexcept
    {
        return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
}

int main()
{
    std::cout << "=== Running S3DA Binary Archive Verification ===\n\n";

    const std::filesystem::path testArchiveDir = "intermediate/tests_run/archives";
    std::filesystem::remove_all(testArchiveDir);
    std::filesystem::create_directories(testArchiveDir);

    std::cout << "[Test] Verifying all 10 sorted .3da categories emit valid 0-entry headers when empty...\n";
    ArchiveWriter emptyWriter;
    for (uint32_t catIdx = 0; catIdx < static_cast<uint32_t>(ArchiveCategory::Count); ++catIdx)
    {
        const auto category = static_cast<ArchiveCategory>(catIdx);
        const auto emitted  = emptyWriter.WriteCategoryArchives(testArchiveDir, category);
        assert(emitted.size() == 1);
        assert(std::filesystem::exists(emitted.front()));
        assert(std::filesystem::file_size(emitted.front()) == sizeof(ArchiveHeader));

        ArchiveReader emptyReader;
        assert(emptyReader.Open(emitted.front()));
        assert(emptyReader.GetCategory() == category);
        assert(emptyReader.GetEntryCount() == 0);
        assert(!emptyReader.Find(AssetId::FromPath("entities/character.mesh")).has_value());
    }
    assert(std::filesystem::exists(testArchiveDir / "Shaders.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Materials.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Meshes01.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Textures01.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Terrain01.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Physics.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Audio01.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Fonts.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Interface.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Scenes.3da"));
    std::cout << "  Passed: All 10 empty .3da category archives written and validated (64-byte S3DA header).\n";

    std::cout << "[Test] Verifying 64-byte payload alignment, multi-shard splitting, and *Patch.3da overrides...\n";
    ArchiveWriter meshWriter;
    const std::string meshPayloadA(600, 'A');
    const std::string meshPayloadB(600, 'B');
    const std::string meshPayloadC(600, 'C');

    const AssetId idShipA = AssetId::FromPath("entities/ship_a.mesh");
    const AssetId idShipB = AssetId::FromPath("entities/ship_b.mesh");
    const AssetId idShipC = AssetId::FromPath("entities/ship_c.mesh");

    meshWriter.AddEntry(idShipA, AsByteSpan(meshPayloadA), 1u);
    meshWriter.AddEntry(idShipB, AsByteSpan(meshPayloadB), 2u);
    meshWriter.AddEntry(idShipC, AsByteSpan(meshPayloadC), 3u);

    // Force shard split at 1200 bytes so 3 x 600B entries split across Meshes01.3da, Meshes02.3da, Meshes03.3da
    const auto meshShards = meshWriter.WriteCategoryArchives(testArchiveDir, ArchiveCategory::Meshes, 1200ull);
    assert(meshShards.size() >= 2);
    assert(std::filesystem::exists(testArchiveDir / "Meshes01.3da"));
    assert(std::filesystem::exists(testArchiveDir / "Meshes02.3da"));

    // Check 64-byte alignment of mapped payload pointers inside Meshes01.3da
    {
        ArchiveReader shardReader;
        assert(shardReader.Open(testArchiveDir / "Meshes01.3da"));
        for (const ArchiveTocEntry& toc : shardReader.Entries())
        {
            assert((toc.dataOffset % ArchivePayloadAlignment) == 0);
            const auto slice = shardReader.Find(AssetId(toc.assetId));
            assert(slice.has_value());
            assert((reinterpret_cast<uintptr_t>(slice->data()) % ArchivePayloadAlignment) == 0);
        }
    }

    // Write a higher-priority MeshesPatch.3da overriding ship_b.mesh
    ArchiveWriter patchWriter;
    constexpr std::string_view patchedShipB = "PATCHED_SHIP_B_V2";
    patchWriter.AddEntry(idShipB, AsByteSpan(patchedShipB), 99u);
    const auto patchFiles = patchWriter.WriteCategoryArchives(
        testArchiveDir,
        ArchiveCategory::Meshes,
        DefaultMaxArchiveShardBytes,
        PatchArchivePriority
    );
    assert(patchFiles.size() == 1);
    assert(patchFiles.front().filename() == "MeshesPatch.3da");

    // Mount entire directory and verify O(1) resolution across shards + patch override
    ArchiveMountTable mountTable;
    const size_t mountedCount = mountTable.MountDirectory(testArchiveDir);
    assert(mountedCount >= 11);
    assert(mountTable.Contains(idShipA));
    assert(mountTable.Contains(idShipB));
    assert(mountTable.Contains(idShipC));

    ArchiveTocEntry resolvedEntryB{};
    const auto spanA = mountTable.Find(idShipA);
    const auto spanB = mountTable.Find(idShipB, &resolvedEntryB);
    const auto spanC = mountTable.Find(idShipC);
    assert(spanA.has_value() && AsStringView(*spanA) == meshPayloadA);
    assert(spanB.has_value() && AsStringView(*spanB) == patchedShipB);
    assert(resolvedEntryB.entryFlags == 99u);
    assert(spanC.has_value() && AsStringView(*spanC) == meshPayloadC);
    mountTable.UnmountAll();
    std::cout << "  Passed: Multi-shard splitting, 64-byte alignment, and MeshesPatch.3da priority override verified.\n";

    std::cout << "[Test] Verifying checksum tamper rejection...\n";
    const std::filesystem::path corruptPath = testArchiveDir / "MeshesPatch.3da";
    {
        std::fstream tamper(corruptPath, std::ios::in | std::ios::out | std::ios::binary);
        assert(tamper.is_open());
        tamper.seekp(sizeof(ArchiveHeader), std::ios::beg);
        const char badByte = static_cast<char>(0xAA);
        tamper.write(&badByte, 1);
    }
    ArchiveReader corruptReader;
    assert(!corruptReader.Open(corruptPath, true));
    std::cout << "  Passed: Corrupted TOC/hash table detected and rejected via 64-bit checksum.\n";

    std::filesystem::remove_all(testArchiveDir);
    std::cout << "\n>>> All S3DA Binary Archive Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
