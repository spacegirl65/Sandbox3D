// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Assets/MappedFile.h"
#include "Renderer/Mesh.h"

#include <cassert>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <utility>

using namespace Sandbox3D;

int main()
{
    std::cout << "=== Running Win32 MappedFile Verification ===\n\n";

    std::cout << "[Test] Mapping character.mesh directly into virtual memory...\n";
    Engine::MappedFile meshMap("resources/entities/character.mesh");
    assert(meshMap.IsOpen());
    assert(!meshMap.IsEmpty());
    assert(meshMap.Size() > sizeof(Renderer::MeshFileHeader));

    const auto headerSlice = meshMap.Slice(0, sizeof(Renderer::MeshFileHeader));
    assert(headerSlice.size() == sizeof(Renderer::MeshFileHeader));

    Renderer::MeshFileHeader header{};
    std::memcpy(&header, headerSlice.data(), sizeof(header));
    assert(header.magic[0] == 'S' && header.magic[1] == '3' && header.magic[2] == 'D' && header.magic[3] == 'M');
    assert(header.vertexCount == 700);
    assert(header.indexCount == 4176);

    // Out-of-bounds and overflow-safe slice checks
    assert(meshMap.Slice(meshMap.Size() + 1, 4).empty());
    assert(meshMap.Slice(4, std::numeric_limits<size_t>::max()).empty());
    std::cout << "  Passed: Mapped view, header slice, and overflow-safe bounds checks verified.\n";

    std::cout << "[Test] Verifying move construction and move assignment...\n";
    const std::byte* originalPtr = meshMap.Data();
    const size_t originalSize    = meshMap.Size();
    Engine::MappedFile movedMap(std::move(meshMap));
    assert(!meshMap.IsOpen());
    assert(meshMap.Data() == nullptr);
    assert(movedMap.IsOpen());
    assert(movedMap.Data() == originalPtr);
    assert(movedMap.Size() == originalSize);
    movedMap.Close();
    assert(!movedMap.IsOpen());
    std::cout << "  Passed: Move transfer and deterministic Close() verified.\n";

    std::cout << "[Test] Verifying zero-byte and non-existent file handling...\n";
    const std::filesystem::path emptyFilePath = "intermediate/tests_run/empty_zero_byte.tmp";
    {
        std::ofstream emptyOut(emptyFilePath, std::ios::binary | std::ios::trunc);
        assert(emptyOut.is_open());
    }
    Engine::MappedFile emptyMap(emptyFilePath);
    assert(emptyMap.IsOpen());
    assert(emptyMap.IsEmpty());
    assert(emptyMap.Bytes().empty());
    emptyMap.Close();
    std::filesystem::remove(emptyFilePath);

    Engine::MappedFile missingMap("resources/does_not_exist_12345.mesh");
    assert(!missingMap.IsOpen());
    assert(missingMap.Bytes().empty());
    std::cout << "  Passed: Zero-byte file and missing path handled gracefully.\n";

    std::cout << "\n>>> All Win32 MappedFile Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
