// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "TerrainGenerator.h"
#include "Renderer/VertexBuffer.h"
#include "Renderer/Mesh.h"

#include <span>
#include <string_view>
#include <vector>

namespace Sandbox3D::Engine::Terrain
{
    using Renderer::Vertex;

#pragma pack(push, 1)
    // Compiled binary terrain header (.trn) layout containing spatial bounds and geographic elevation metadata
    struct TerrainFileHeader
    {
        char     magic[4]{ 'S', '3', 'T', 'R' };
        uint32_t version{ 1 };
        uint32_t vertexCount{ 0 };
        uint32_t indexCount{ 0 };
        float    minX{ 0.0f };
        float    minY{ 0.0f };
        float    minZ{ 0.0f };
        float    maxX{ 0.0f };
        float    maxY{ 0.0f };
        float    maxZ{ 0.0f };
        double   originX{ 0.0 };
        double   originZ{ 0.0 };
        double   width{ 0.0 };
        double   depth{ 0.0 };
        float    minElevation{ 0.0f };
        float    maxElevation{ 0.0f };
    };

    // Binary DTM heightmap header format for pre-processed LiDAR datasets
    struct DtmHeightmapHeader
    {
        char     magic[4]{ 'D', 'T', 'M', '1' };
        uint32_t resolutionX{ 0 };
        uint32_t resolutionZ{ 0 };
        double   originX{ 0.0 };
        double   originZ{ 0.0 };
        double   width{ 0.0 };
        double   depth{ 0.0 };
        float    minElevation{ 0.0f };
        float    maxElevation{ 0.0f };
    };
#pragma pack(pop)

    static_assert(sizeof(TerrainFileHeader) == 80, "TerrainFileHeader must be exactly 80 bytes.");

    // CPU-side vertex and index buffers generated for terrain surfaces or cubic cells
    struct TerrainMeshData
    {
        std::vector<Vertex>   vertices;
        std::vector<uint32_t> indices;

        [[nodiscard]] bool IsEmpty() const noexcept { return vertices.empty() || indices.empty(); }
    };

    // Pre-baked LiDAR terrain lighting data containing ambient occlusion, crevice depth, and directional horizon angle maps
    struct LidarOcclusionMaps
    {
        std::vector<uint8_t> ambientOcclusionMap;
        std::vector<uint8_t> horizonAnglesMap0;
        std::vector<uint8_t> horizonAnglesMap1;

        [[nodiscard]] bool IsEmpty() const noexcept
        {
            return ambientOcclusionMap.empty() || horizonAnglesMap0.empty() || horizonAnglesMap1.empty();
        }
    };

    // GPU-ready heightfield, continuous macro normal, and landscape palette maps for decoupled terrain shading and clipmap displacement
    struct TerrainGpuMaps
    {
        std::vector<float>    heightfieldMap;
        std::vector<int16_t>  macroNormalMap;
        std::vector<uint16_t> paletteColorMap;

        [[nodiscard]] bool IsEmpty() const noexcept
        {
            return heightfieldMap.empty() || macroNormalMap.empty() || paletteColorMap.empty();
        }
    };

    // Constructs indexed CPU terrain geometry from continuous procedural generators or elevation datasets
    class TerrainMesh final
    {
    public:
        TerrainMesh() = default;
        ~TerrainMesh() = default;

        // Generates alternating (checkerboard) triangle indices for a regular grid to eliminate directional diagonal bias
        [[nodiscard]] static std::vector<uint32_t> GenerateAlternatingIndices(
            uint32_t resolutionX,
            uint32_t resolutionZ
        );

        // Generates spatially tiled alternating triangle indices and per-tile bounding spheres for fine-grained cascade culling
        [[nodiscard]] static std::vector<uint32_t> GenerateTiledAlternatingIndices(
            std::span<const Vertex> vertices,
            uint32_t resolutionX,
            uint32_t resolutionZ,
            std::vector<Renderer::MeshCluster>& outClusters,
            uint32_t tileQuads = 32
        );

        // Generates an indexed mesh covering the specified bounds sampled at the given resolution
        [[nodiscard]] static TerrainMeshData Generate(
            const TerrainGenerator& generator,
            double width,
            double depth,
            uint32_t resolutionX,
            uint32_t resolutionZ,
            const Maths::Vec3D& offset = Maths::Vec3D(0.0, 0.0, 0.0)
        );

        // Generates an indexed mesh from raw elevation samples (e.g. from LiDAR DTM tiles)
        [[nodiscard]] static TerrainMeshData GenerateFromHeightmap(
            std::span<const float> elevations,
            uint32_t resolutionX,
            uint32_t resolutionZ,
            double width,
            double depth,
            const Maths::Vec3D& offset = Maths::Vec3D(0.0, 0.0, 0.0)
        );

        // Decodes a compiled binary terrain (.trn) or binary DTM heightmap directly from an in-memory byte span
        [[nodiscard]] static TerrainMeshData GenerateFromMemory(
            std::span<const std::byte> data,
            const Maths::Vec3D& offset = Maths::Vec3D(0.0, 0.0, 0.0),
            TerrainFileHeader* outHeader = nullptr
        );

        // Loads a compiled binary terrain (.trn) or binary DTM heightmap and generates the indexed CPU mesh
        [[nodiscard]] static TerrainMeshData GenerateFromFile(
            std::string_view filePath,
            const Maths::Vec3D& offset = Maths::Vec3D(0.0, 0.0, 0.0),
            TerrainFileHeader* outHeader = nullptr
        );


        // Applies the procedural multi-layer landscape palette (altitudinal vegetation belts, limestone scars, crevices, and rock crags)
        static void ApplyProceduralPalette(
            std::span<Vertex> vertices,
            const TerrainConfig& config,
            float minElevation,
            float maxElevation,
            uint32_t gridResX = 0,
            uint32_t gridResZ = 0
        );

        // Computes pre-baked LiDAR horizon ambient occlusion, multi-scale crevice depth, and directional horizon angle maps
        [[nodiscard]] static LidarOcclusionMaps ComputeLidarHorizonOcclusion(
            std::span<const float> elevations,
            uint32_t resolutionX,
            uint32_t resolutionZ,
            double width,
            double depth
        );

        // Computes GPU-ready heightfield (R32_FLOAT), isotropic Scharr macro normal (R16G16_SNORM), and landscape palette (R16G16B16A16_UNORM) maps
        [[nodiscard]] static TerrainGpuMaps ComputeTerrainGpuMaps(
            std::span<const float> elevations,
            std::span<const Vertex> vertices,
            uint32_t resolutionX,
            uint32_t resolutionZ,
            double width,
            double depth
        );
    };
}

