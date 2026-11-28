// Copyright © 2026 spacegirl65. All Rights Reserved.

#pragma once

#include "VertexBuffer.h"
#include "IndexBuffer.h"
#include "Maths/Maths.h"

#include <cstddef>
#include <d3d12.h>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Sandbox3D::Renderer
{
    using Maths::Vec4;
    using Maths::BoundingBox;
    using Maths::BoundingSphere;

#pragma pack(push, 1)
    // Compiled binary mesh header (.mesh) layout for direct GPU streaming
    struct MeshFileHeader
    {
        char     magic[4]{ 'S', '3', 'D', 'M' };
        uint32_t version{ 1 };
        uint32_t vertexCount{ 0 };
        uint32_t indexCount{ 0 };
        float    minX{ 0.0f };
        float    minY{ 0.0f };
        float    minZ{ 0.0f };
        float    maxX{ 0.0f };
        float    maxY{ 0.0f };
        float    maxZ{ 0.0f };
    };
#pragma pack(pop)

    static_assert(sizeof(MeshFileHeader) == 40, "MeshFileHeader must be exactly 40 bytes.");

    // Contiguous index buffer sub-range with local bounding sphere for fine-grained spatial culling
    struct MeshCluster
    {
        uint32_t       startIndex{ 0 };
        uint32_t       indexCount{ 0 };
        BoundingSphere boundingSphere{};
    };

    // Generalised geometry mesh encapsulating arbitrary vertex and index buffers with spatial bounding volumes
    class Mesh final
    {
    public:
        Mesh() = default;
        ~Mesh() = default;

        Mesh(const Mesh&) = delete;
        Mesh& operator=(const Mesh&) = delete;
        Mesh(Mesh&&) noexcept = default;
        Mesh& operator=(Mesh&&) noexcept = default;

        // Initialise with non-indexed vertices (draw via DrawInstanced)
        void Initialise(ID3D12Device* device, std::span<const Vertex> vertices);

        // Initialise with 16-bit indexed vertices (draw via DrawIndexedInstanced)
        void Initialise(ID3D12Device* device, std::span<const Vertex> vertices, std::span<const uint16_t> indices);

        // Initialise with 32-bit indexed vertices (draw via DrawIndexedInstanced)
        void Initialise(ID3D12Device* device, std::span<const Vertex> vertices, std::span<const uint32_t> indices);

        // Initialises geometry directly from an in-memory compiled binary mesh (.mesh) byte span without copying vertex/index arrays
        bool InitialiseFromMemory(
            ID3D12Device* device,
            std::span<const std::byte> data,
            std::string_view name = {},
            MeshFileHeader* outHeader = nullptr
        );

        // Allocates and initialises a mesh directly from an in-memory compiled binary mesh (.mesh) byte span
        [[nodiscard]] static std::shared_ptr<Mesh> LoadFromMemory(
            ID3D12Device* device,
            std::span<const std::byte> data,
            std::string_view name = {},
            MeshFileHeader* outHeader = nullptr
        );

        // Loads a compiled binary mesh (.mesh) file into GPU memory
        [[nodiscard]] static std::shared_ptr<Mesh> LoadFromFile(
            ID3D12Device* device,
            std::string_view filePath,
            MeshFileHeader* outHeader = nullptr
        );

        // Saves geometry vertices and indices directly to disk as a binary .mesh file
        static bool SaveToFile(
            std::string_view filePath,
            std::span<const Vertex> vertices,
            std::span<const uint32_t> indices
        );

        // Binds geometry buffers to the Input Assembler without drawing
        void Bind(ID3D12GraphicsCommandList* commandList) const noexcept;

        // Issues draw calls on currently bound buffers for single or multiple instances
        void DrawBound(
            ID3D12GraphicsCommandList* commandList,
            uint32_t instanceCount = 1,
            uint32_t startInstance = 0
        ) const noexcept;

        // Issues an indexed draw call for a specific index buffer sub-range on currently bound buffers
        void DrawSubRangeBound(
            ID3D12GraphicsCommandList* commandList,
            uint32_t startIndex,
            uint32_t indexCount,
            uint32_t instanceCount = 1,
            uint32_t startInstance = 0
        ) const noexcept;

        void SetClusters(std::vector<MeshCluster> clusters) noexcept { m_clusters = std::move(clusters); }
        [[nodiscard]] std::span<const MeshCluster> GetClusters() const noexcept { return m_clusters; }

        // Binds geometry buffers and issues a single-instance draw call
        void Draw(ID3D12GraphicsCommandList* commandList) const noexcept;

        [[nodiscard]] const std::string& GetName() const noexcept { return m_name; }
        void SetName(std::string_view name) { m_name = name; }

        [[nodiscard]] bool IsInitialised() const noexcept { return m_vertexBuffer.GetVertexCount() > 0; }
        [[nodiscard]] bool IsIndexed() const noexcept { return m_isIndexed; }
        [[nodiscard]] const VertexBuffer& GetVertexBuffer() const noexcept { return m_vertexBuffer; }
        [[nodiscard]] const IndexBuffer& GetIndexBuffer() const noexcept { return m_indexBuffer; }
        [[nodiscard]] const BoundingBox& GetBoundingBox() const noexcept { return m_boundingBox; }
        [[nodiscard]] const BoundingSphere& GetBoundingSphere() const noexcept { return m_boundingSphere; }
        void SetBoundingBox(const BoundingBox& box) noexcept { m_boundingBox = box; }
        void SetBoundingSphere(const BoundingSphere& sphere) noexcept { m_boundingSphere = sphere; }
        [[nodiscard]] size_t GetTriangleCount() const noexcept
        {
            if (m_isIndexed)
            {
                return static_cast<size_t>(m_indexBuffer.GetIndexCount()) / 3;
            }
            return static_cast<size_t>(m_vertexBuffer.GetVertexCount()) / 3;
        }
        [[nodiscard]] size_t GetVertexCount() const noexcept { return m_vertexBuffer.GetVertexCount(); }

        // --- Standard Geometric Mesh Factories ---

        // General planar quad with 4 corner vertices and 6 indices
        [[nodiscard]] static std::shared_ptr<Mesh> CreateQuad(
            ID3D12Device* device,
            float width = 1.0f,
            float height = 1.0f,
            const Vec4& color = Vec4::White()
        );

        // Horizontal planar quad in the XZ plane at constant height y (double-sided with top and bottom faces)
        [[nodiscard]] static std::shared_ptr<Mesh> CreateHorizontalPlane(
            ID3D12Device* device,
            float minX,
            float maxX,
            float minZ,
            float maxZ,
            float y = 0.0f,
            const Vec4& color = Vec4::White()
        );

        // 3D Box / Cube mesh centred at the origin
        [[nodiscard]] static std::shared_ptr<Mesh> CreateCube(
            ID3D12Device* device,
            float size = 1.0f,
            const Vec4& color = Vec4::White()
        );

        // 3D Cone mesh centred vertically at the origin [-height/2, height/2]
        [[nodiscard]] static std::shared_ptr<Mesh> CreateCone(
            ID3D12Device* device,
            float radius = 0.5f,
            float height = 1.0f,
            uint32_t segments = 36,
            const Vec4& color = Vec4::White()
        );

        // 3D Sphere mesh centred at the origin
        [[nodiscard]] static std::shared_ptr<Mesh> CreateSphere(
            ID3D12Device* device,
            float radius = 0.5f,
            uint32_t sliceCount = 36,
            uint32_t stackCount = 18,
            const Vec4& color = Vec4::White()
        );

        // 3D Coordinate Frame Axes (X = Red, Y = Green, Z = Blue) with solid shafts and arrowhead tips
        [[nodiscard]] static std::shared_ptr<Mesh> CreateCoordinateAxes(
            ID3D12Device* device,
            float shaftLength = 0.68f,
            float shaftRadius = 0.032f,
            float tipLength = 0.20f,
            float tipRadius = 0.075f,
            const Vec4& colorX = Vec4(0.70f, 0.12f, 0.12f, 1.0f),
            const Vec4& colorY = Vec4(0.10f, 0.55f, 0.15f, 1.0f),
            const Vec4& colorZ = Vec4(0.10f, 0.28f, 0.68f, 1.0f)
        );

        // 3D Wireframe Box mesh centred at the origin with solid edge shafts and optional translucent boundary faces
        [[nodiscard]] static std::shared_ptr<Mesh> CreateWireframeBox(
            ID3D12Device* device,
            float size = 1.0f,
            float lineWidth = 0.003f,
            const Vec4& color = Vec4::White(),
            const Vec4& faceColor = Vec4(1.0f, 1.0f, 1.0f, 0.0f)
        );

    private:
        std::string              m_name;
        VertexBuffer             m_vertexBuffer;
        IndexBuffer    m_indexBuffer;
        BoundingBox              m_boundingBox{};
        BoundingSphere           m_boundingSphere{};
        std::vector<MeshCluster> m_clusters;
        bool                     m_isIndexed{ false };
    };
}

