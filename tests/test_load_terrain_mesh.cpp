// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Engine/Terrain/TerrainMesh.h"
#include "Renderer/Mesh.h"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace Sandbox3D;

int main()
{
    std::cout << "=== Running Terrain .trn Loading Verification ===\n\n";

    std::cout << "[Test] Verifying garsdale.trn binary header and extents...\n";
    Engine::Terrain::TerrainFileHeader header{};
    auto meshData = Engine::Terrain::TerrainMesh::GenerateFromFile(
        "resources/environment/terrain/garsdale.trn",
        Maths::Vec3D(0.0, 0.0, 0.0),
        &header
    );

    assert(!meshData.IsEmpty() && "Terrain mesh data should not be empty!");
    assert(header.magic[0] == 'S' && header.magic[1] == '3' && header.magic[2] == 'T' && header.magic[3] == 'R');
    assert(header.version == 1);
    assert(header.vertexCount == 500000);
    assert(header.indexCount == 2991006);
    std::cout << "  Passed: Magic 'S3TR', version " << header.version
              << ", vertices: " << header.vertexCount
              << ", indices: " << header.indexCount << "\n";

    std::cout << "[Test] Verifying spatial dimensions and elevation bounds...\n";
    assert(std::abs(header.width - 15000.0) < 1.0);
    assert(std::abs(header.depth - 7500.0) < 1.0);
    assert(header.minElevation > 50.0f && header.minElevation < 250.0f);
    assert(header.maxElevation > 600.0f && header.maxElevation < 850.0f);
    std::cout << "  Passed: Width " << header.width << "m, Depth " << header.depth << "m\n";
    std::cout << "  Passed: Elevation range [" << header.minElevation << "m, " << header.maxElevation << "m]\n";

    std::cout << "[Test] Verifying vertex attributes and index bounds...\n";
    assert(meshData.vertices.size() == 500000);
    assert(meshData.indices.size() == 2991006);
    for (size_t i = 0; i < 1000; ++i)
    {
        assert(meshData.indices[i] < 500000);
    }

    std::cout << "\n>>> All Terrain .trn Loading Verification Tests PASSED Successfully! <<<\n";
    return 0;
}
