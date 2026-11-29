// Copyright © 2026 spacegirl65. All Rights Reserved.

#include "Mesh.h"
#include "Engine/MappedFile.h"

#include <cstring>
#include <filesystem>
#include <fstream>

namespace Sandbox3D::Renderer
{
    void Mesh::Initialise(ID3D12Device* device, std::span<const Vertex> vertices)
    {
        m_vertexBuffer.Initialise(device, vertices);
        m_boundingBox    = m_vertexBuffer.GetBoundingBox();
        m_boundingSphere = m_vertexBuffer.GetBoundingSphere();
        m_isIndexed      = false;
    }

    void Mesh::Initialise(ID3D12Device* device, std::span<const Vertex> vertices, std::span<const uint16_t> indices)
    {
        m_vertexBuffer.Initialise(device, vertices);
        m_indexBuffer.Initialise(device, indices);
        m_boundingBox    = m_vertexBuffer.GetBoundingBox();
        m_boundingSphere = m_vertexBuffer.GetBoundingSphere();
        m_isIndexed      = true;
    }

    void Mesh::Initialise(ID3D12Device* device, std::span<const Vertex> vertices, std::span<const uint32_t> indices)
    {
        m_vertexBuffer.Initialise(device, vertices);
        m_indexBuffer.Initialise(device, indices);
        m_boundingBox    = m_vertexBuffer.GetBoundingBox();
        m_boundingSphere = m_vertexBuffer.GetBoundingSphere();
        m_isIndexed      = true;
    }

    bool Mesh::InitialiseFromMemory(
        ID3D12Device* device,
        std::span<const std::byte> data,
        std::string_view name,
        MeshFileHeader* outHeader
    )
    {
        if (data.size() < sizeof(MeshFileHeader))
        {
            return false;
        }

        MeshFileHeader header{};
        std::memcpy(&header, data.data(), sizeof(MeshFileHeader));
        if (header.magic[0] != 'S' || header.magic[1] != '3' || header.magic[2] != 'D' || header.magic[3] != 'M')
        {
            return false;
        }

        if (header.vertexCount == 0)
        {
            return false;
        }

        struct LegacyVertexV1
        {
            Maths::Vec3 position;
            Maths::Vec3 normal;
            Maths::Vec4 color;
        };

        size_t fileVertexStride = 0;
        if (header.version == 1u)
        {
            fileVertexStride = sizeof(LegacyVertexV1);
        }
        else if (header.version == 2u)
        {
            fileVertexStride = sizeof(Vertex);
        }
        else
        {
            return false;
        }

        const size_t vertexByteSize = static_cast<size_t>(header.vertexCount) * fileVertexStride;
        const size_t indexByteSize  = static_cast<size_t>(header.indexCount) * sizeof(uint32_t);
        const size_t requiredBytes  = sizeof(MeshFileHeader) + vertexByteSize + indexByteSize;
        if (data.size() < requiredBytes)
        {
            return false;
        }

        if (outHeader)
        {
            *outHeader = header;
        }

        if (!name.empty())
        {
            std::string meshPath = std::filesystem::path(name).generic_string();
            constexpr std::string_view resourcesPrefix = "resources/";
            if (meshPath.starts_with(resourcesPrefix))
            {
                meshPath.erase(0, resourcesPrefix.size());
            }
            SetName(meshPath);
        }

        std::vector<Vertex> convertedVertices;
        std::span<const Vertex> vertices;
        if (header.version == 1u)
        {
            const auto* legacyPtr = reinterpret_cast<const LegacyVertexV1*>(data.data() + sizeof(MeshFileHeader));
            convertedVertices.resize(header.vertexCount);
            for (uint32_t i = 0; i < header.vertexCount; ++i)
            {
                convertedVertices[i].position = legacyPtr[i].position;
                convertedVertices[i].normal   = legacyPtr[i].normal;
                convertedVertices[i].color    = legacyPtr[i].color;
                convertedVertices[i].texCoord = Maths::Vec2(0.0f, 0.0f);
            }
            vertices = convertedVertices;
        }
        else
        {
            const auto* vertexPtr = reinterpret_cast<const Vertex*>(data.data() + sizeof(MeshFileHeader));
            vertices = std::span<const Vertex>(vertexPtr, header.vertexCount);
        }

        if (header.indexCount > 0)
        {
            const auto* indexPtr = reinterpret_cast<const uint32_t*>(data.data() + sizeof(MeshFileHeader) + vertexByteSize);
            const std::span<const uint32_t> indices(indexPtr, header.indexCount);

            if (device)
            {
                Initialise(device, vertices, indices);
            }
            else
            {
                m_isIndexed = true;
            }
        }
        else if (device)
        {
            Initialise(device, vertices);
        }
        else
        {
            m_isIndexed = false;
        }

        if (!device)
        {
            const Maths::Vec3 minBounds(header.minX, header.minY, header.minZ);
            const Maths::Vec3 maxBounds(header.maxX, header.maxY, header.maxZ);
            m_boundingBox = BoundingBox(minBounds, maxBounds);
            constexpr float halfFactor = 0.5f;
            const Maths::Vec3 centre = (minBounds + maxBounds) * halfFactor;
            m_boundingSphere = BoundingSphere(centre, (maxBounds - centre).Length());
        }

        return true;
    }

    std::shared_ptr<Mesh> Mesh::LoadFromMemory(
        ID3D12Device* device,
        std::span<const std::byte> data,
        std::string_view name,
        MeshFileHeader* outHeader
    )
    {
        auto mesh = std::make_shared<Mesh>();
        if (!mesh->InitialiseFromMemory(device, data, name, outHeader))
        {
            return nullptr;
        }
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::LoadFromFile(
        ID3D12Device* device,
        std::string_view filePath,
        MeshFileHeader* outHeader
    )
    {
        const Engine::MappedFile mapped(std::filesystem::path{ filePath });
        if (!mapped.IsOpen() || mapped.Size() < sizeof(MeshFileHeader))
        {
            return nullptr;
        }

        return LoadFromMemory(device, mapped.Bytes(), filePath, outHeader);
    }

    bool Mesh::SaveToFile(
        std::string_view filePath,
        std::span<const Vertex> vertices,
        std::span<const uint32_t> indices
    )
    {
        if (vertices.empty())
        {
            return false;
        }

        const std::filesystem::path path(filePath);
        if (path.has_parent_path())
        {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
        }

        std::ofstream file(path, std::ios::binary);
        if (!file.is_open())
        {
            return false;
        }

        MeshFileHeader header{};
        header.version     = 2u;
        header.magic[0] = 'S';
        header.magic[1] = '3';
        header.magic[2] = 'D';
        header.magic[3] = 'M';
        header.version  = 1;
        header.vertexCount = static_cast<uint32_t>(vertices.size());
        header.indexCount  = static_cast<uint32_t>(indices.size());

        // Evaluate bounding box across all vertex positions
        Vec3 minPt = vertices[0].position;
        Vec3 maxPt = vertices[0].position;
        for (const auto& v : vertices)
        {
            minPt = Vec3::Min(minPt, v.position);
            maxPt = Vec3::Max(maxPt, v.position);
        }

        header.minX = minPt.x;
        header.minY = minPt.y;
        header.minZ = minPt.z;
        header.maxX = maxPt.x;
        header.maxY = maxPt.y;
        header.maxZ = maxPt.z;

        file.write(reinterpret_cast<const char*>(&header), sizeof(header));
        file.write(reinterpret_cast<const char*>(vertices.data()), static_cast<std::streamsize>(vertices.size() * sizeof(Vertex)));
        if (!indices.empty())
        {
            file.write(reinterpret_cast<const char*>(indices.data()), static_cast<std::streamsize>(indices.size() * sizeof(uint32_t)));
        }

        return file.good();
    }

    void Mesh::Bind(ID3D12GraphicsCommandList* commandList) const noexcept
    {
        if (!IsInitialised() || !commandList)
        {
            return;
        }

        const D3D12_VERTEX_BUFFER_VIEW vbView = m_vertexBuffer.GetView();
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->IASetVertexBuffers(0, 1, &vbView);

        if (m_isIndexed)
        {
            const D3D12_INDEX_BUFFER_VIEW ibView = m_indexBuffer.GetView();
            commandList->IASetIndexBuffer(&ibView);
        }
    }

    void Mesh::DrawBound(
        ID3D12GraphicsCommandList* commandList,
        uint32_t instanceCount,
        uint32_t startInstance
    ) const noexcept
    {
        if (!IsInitialised() || !commandList || instanceCount == 0)
        {
            return;
        }

        if (m_isIndexed)
        {
            commandList->DrawIndexedInstanced(m_indexBuffer.GetIndexCount(), instanceCount, 0, 0, startInstance);
        }
        else
        {
            commandList->DrawInstanced(m_vertexBuffer.GetVertexCount(), instanceCount, 0, startInstance);
        }
    }

    void Mesh::DrawSubRangeBound(
        ID3D12GraphicsCommandList* commandList,
        uint32_t startIndex,
        uint32_t indexCount,
        uint32_t instanceCount,
        uint32_t startInstance
    ) const noexcept
    {
        if (!IsInitialised() || !m_isIndexed || !commandList || indexCount == 0 || instanceCount == 0)
        {
            return;
        }

        commandList->DrawIndexedInstanced(indexCount, instanceCount, startIndex, 0, startInstance);
    }

    void Mesh::Draw(ID3D12GraphicsCommandList* commandList) const noexcept
    {
        Bind(commandList);
        DrawBound(commandList, 1, 0);
    }

    std::shared_ptr<Mesh> Mesh::CreateQuad(
        ID3D12Device* device,
        float width,
        float height,
        const Vec4& color
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("Quad");

        const float halfW = width * 0.5f;
        const float halfH = height * 0.5f;
        const Vec3 quadNormal(0.0f, 0.0f, -1.0f);

        const Vertex vertices[4] = {
            { Vec3(-halfW, -halfH, 0.0f), quadNormal, color, Maths::Vec2(0.0f, 1.0f) }, // Bottom-Left
            { Vec3(-halfW,  halfH, 0.0f), quadNormal, color, Maths::Vec2(0.0f, 0.0f) }, // Top-Left
            { Vec3( halfW,  halfH, 0.0f), quadNormal, color, Maths::Vec2(1.0f, 0.0f) }, // Top-Right
            { Vec3( halfW, -halfH, 0.0f), quadNormal, color, Maths::Vec2(1.0f, 1.0f) }  // Bottom-Right
        };

        const uint16_t indices[6] = {
            0, 1, 2,
            0, 2, 3
        };

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::CreateHorizontalPlane(
        ID3D12Device* device,
        float minX,
        float maxX,
        float minZ,
        float maxZ,
        float y,
        const Vec4& color
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("HorizontalPlane");

        const Vec3 normalUp(0.0f, 1.0f, 0.0f);
        const Vec3 normalDown(0.0f, -1.0f, 0.0f);

        const Vertex vertices[8] = {
            // Top face (+Y normal)
            { Vec3(minX, y, minZ), normalUp, color },
            { Vec3(minX, y, maxZ), normalUp, color },
            { Vec3(maxX, y, maxZ), normalUp, color },
            { Vec3(maxX, y, minZ), normalUp, color },

            // Bottom face (-Y normal)
            { Vec3(minX, y, minZ), normalDown, color },
            { Vec3(minX, y, maxZ), normalDown, color },
            { Vec3(maxX, y, maxZ), normalDown, color },
            { Vec3(maxX, y, minZ), normalDown, color }
        };

        // Clockwise winding orders in DirectX Left-Handed space
        const uint16_t indices[12] = {
            // Top face: clockwise when viewed looking down from +Y
            0, 1, 2,
            0, 2, 3,

            // Bottom face: clockwise when viewed looking up from -Y
            4, 6, 5,
            4, 7, 6
        };

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::CreateCube(
        ID3D12Device* device,
        float size,
        const Vec4& color
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("Cube");

        const float h = size * 0.5f;

        // 24 vertices (4 per face) with outward-facing surface normals
        const Vec3 normalFront( 0.0f,  0.0f,  1.0f);
        const Vec3 normalBack ( 0.0f,  0.0f, -1.0f);
        const Vec3 normalTop  ( 0.0f,  1.0f,  0.0f);
        const Vec3 normalBottom(0.0f, -1.0f,  0.0f);
        const Vec3 normalRight( 1.0f,  0.0f,  0.0f);
        const Vec3 normalLeft (-1.0f,  0.0f,  0.0f);

        const Vertex vertices[24] = {
            // Front face (+Z in LH: facing forward)
            { Vec3(-h, -h,  h), normalFront, color, Maths::Vec2(0.0f, 1.0f) }, { Vec3(-h,  h,  h), normalFront, color, Maths::Vec2(0.0f, 0.0f) }, { Vec3( h,  h,  h), normalFront, color, Maths::Vec2(1.0f, 0.0f) }, { Vec3( h, -h,  h), normalFront, color, Maths::Vec2(1.0f, 1.0f) },
            // Back face (-Z)
            { Vec3( h, -h, -h), normalBack,  color, Maths::Vec2(0.0f, 1.0f) }, { Vec3( h,  h, -h), normalBack,  color, Maths::Vec2(0.0f, 0.0f) }, { Vec3(-h,  h, -h), normalBack,  color, Maths::Vec2(1.0f, 0.0f) }, { Vec3(-h, -h, -h), normalBack,  color, Maths::Vec2(1.0f, 1.0f) },
            // Top face (+Y)
            { Vec3(-h,  h,  h), normalTop,   color, Maths::Vec2(0.0f, 1.0f) }, { Vec3(-h,  h, -h), normalTop,   color, Maths::Vec2(0.0f, 0.0f) }, { Vec3( h,  h, -h), normalTop,   color, Maths::Vec2(1.0f, 0.0f) }, { Vec3( h,  h,  h), normalTop,   color, Maths::Vec2(1.0f, 1.0f) },
            // Bottom face (-Y)
            { Vec3(-h, -h, -h), normalBottom,color, Maths::Vec2(0.0f, 1.0f) }, { Vec3(-h, -h,  h), normalBottom,color, Maths::Vec2(0.0f, 0.0f) }, { Vec3( h, -h,  h), normalBottom,color, Maths::Vec2(1.0f, 0.0f) }, { Vec3( h, -h, -h), normalBottom,color, Maths::Vec2(1.0f, 1.0f) },
            // Right face (+X)
            { Vec3( h, -h,  h), normalRight, color, Maths::Vec2(0.0f, 1.0f) }, { Vec3( h,  h,  h), normalRight, color, Maths::Vec2(0.0f, 0.0f) }, { Vec3( h,  h, -h), normalRight, color, Maths::Vec2(1.0f, 0.0f) }, { Vec3( h, -h, -h), normalRight, color, Maths::Vec2(1.0f, 1.0f) },
            // Left face (-X)
            { Vec3(-h, -h, -h), normalLeft,  color, Maths::Vec2(0.0f, 1.0f) }, { Vec3(-h,  h, -h), normalLeft,  color, Maths::Vec2(0.0f, 0.0f) }, { Vec3(-h,  h,  h), normalLeft,  color, Maths::Vec2(1.0f, 0.0f) }, { Vec3(-h, -h,  h), normalLeft,  color, Maths::Vec2(1.0f, 1.0f) }
        };

        // Outward-facing clockwise winding order in DirectX Left-Handed screen space
        const uint16_t indices[36] = {
            0,  2,  1,  0,  3,  2,  // Front (+Z)
            4,  6,  5,  4,  7,  6,  // Back (-Z)
            8, 10,  9,  8, 11, 10,  // Top (+Y)
            12, 14, 13, 12, 15, 14, // Bottom (-Y)
            16, 18, 17, 16, 19, 18, // Right (+X)
            20, 22, 21, 20, 23, 22  // Left (-X)
        };

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::CreateCone(
        ID3D12Device* device,
        float radius,
        float height,
        uint32_t segments,
        const Vec4& color
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("Cone");

        if (segments < 3)
        {
            segments = 3;
        }

        const float halfH      = height * 0.5f;
        const float slantAngle = std::atan2(radius, height);
        const float cosSlant   = std::cos(slantAngle);
        const float sinSlant   = std::sin(slantAngle);

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;

        // Base cap (at y = -halfH) with normal pointing downward (0, -1, 0)
        const uint16_t baseCenterIdx = static_cast<uint16_t>(vertices.size());
        vertices.push_back({ Vec3(0.0f, -halfH, 0.0f), Vec3(0.0f, -1.0f, 0.0f), color });

        const uint16_t baseRimStart = static_cast<uint16_t>(vertices.size());
        for (uint32_t i = 0; i < segments; ++i)
        {
            const float theta = (Maths::TwoPi<float> * static_cast<float>(i)) / static_cast<float>(segments);
            const float x     = radius * std::cos(theta);
            const float z     = radius * std::sin(theta);
            vertices.push_back({ Vec3(x, -halfH, z), Vec3(0.0f, -1.0f, 0.0f), color });
        }

        for (uint32_t i = 0; i < segments; ++i)
        {
            const uint16_t curr = static_cast<uint16_t>(baseRimStart + i);
            const uint16_t next = static_cast<uint16_t>(baseRimStart + ((i + 1) % segments));
            // Outward downward (-Y) winding: center, curr, next
            indices.push_back(baseCenterIdx);
            indices.push_back(curr);
            indices.push_back(next);
        }

        // Lateral cone surface (mantle) with outward slant normals
        for (uint32_t i = 0; i < segments; ++i)
        {
            const float theta0   = (Maths::TwoPi<float> * static_cast<float>(i)) / static_cast<float>(segments);
            const float theta1   = (Maths::TwoPi<float> * static_cast<float>(i + 1)) / static_cast<float>(segments);
            const float thetaMid = 0.5f * (theta0 + theta1);

            const Vec3 p0(radius * std::cos(theta0), -halfH, radius * std::sin(theta0));
            const Vec3 p1(radius * std::cos(theta1), -halfH, radius * std::sin(theta1));
            const Vec3 apex(0.0f, halfH, 0.0f);

            const Vec3 n0(std::cos(theta0) * cosSlant, sinSlant, std::sin(theta0) * cosSlant);
            const Vec3 n1(std::cos(theta1) * cosSlant, sinSlant, std::sin(theta1) * cosSlant);
            const Vec3 nApex(std::cos(thetaMid) * cosSlant, sinSlant, std::sin(thetaMid) * cosSlant);

            const uint16_t triStart = static_cast<uint16_t>(vertices.size());
            vertices.push_back({ apex, nApex.Normalised(), color });
            vertices.push_back({ p0,   n0.Normalised(),   color });
            vertices.push_back({ p1,   n1.Normalised(),   color });

            // Clockwise winding facing outward: apex, p1, p0
            indices.push_back(triStart);
            indices.push_back(triStart + 2);
            indices.push_back(triStart + 1);
        }

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::CreateSphere(
        ID3D12Device* device,
        float radius,
        uint32_t sliceCount,
        uint32_t stackCount,
        const Vec4& color
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("Sphere");

        if (sliceCount < 3)
        {
            sliceCount = 3;
        }
        if (stackCount < 2)
        {
            stackCount = 2;
        }

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;

        // Top pole vertex (normal points straight up +Y)
        const uint16_t topPoleIdx = static_cast<uint16_t>(vertices.size());
        vertices.push_back({ Vec3(0.0f, radius, 0.0f), Vec3(0.0f, 1.0f, 0.0f), color });

        // Intermediate stack rings (excluding top and bottom poles)
        const float phiStep   = Maths::Pi<float> / static_cast<float>(stackCount);
        const float thetaStep = Maths::TwoPi<float> / static_cast<float>(sliceCount);

        for (uint32_t i = 1; i < stackCount; ++i)
        {
            const float phi    = static_cast<float>(i) * phiStep;
            const float sinPhi = std::sin(phi);
            const float cosPhi = std::cos(phi);

            for (uint32_t j = 0; j < sliceCount; ++j)
            {
                const float theta    = static_cast<float>(j) * thetaStep;
                const float sinTheta = std::sin(theta);
                const float cosTheta = std::cos(theta);

                const Vec3 normal(sinPhi * cosTheta, cosPhi, sinPhi * sinTheta);
                const Vec3 position = normal * radius;
                const float u = static_cast<float>(j) / static_cast<float>(sliceCount);
                const float v = static_cast<float>(i) / static_cast<float>(stackCount);

                vertices.push_back({ position, normal.Normalised(), color, Maths::Vec2(u, v) });
            }
        }

        // Bottom pole vertex (normal points straight down -Y)
        const uint16_t bottomPoleIdx = static_cast<uint16_t>(vertices.size());
        vertices.push_back({ Vec3(0.0f, -radius, 0.0f), Vec3(0.0f, -1.0f, 0.0f), color });

        // Indices for top cap (connecting top pole to first ring)
        for (uint32_t j = 0; j < sliceCount; ++j)
        {
            const uint16_t curr = static_cast<uint16_t>(1 + j);
            const uint16_t next = static_cast<uint16_t>(1 + ((j + 1) % sliceCount));

            // Clockwise winding facing outward: topPole, next, curr
            indices.push_back(topPoleIdx);
            indices.push_back(next);
            indices.push_back(curr);
        }

        // Indices for intermediate quads between rings
        for (uint32_t i = 0; i < stackCount - 2; ++i)
        {
            const uint16_t rowA = static_cast<uint16_t>(1 + i * sliceCount);
            const uint16_t rowB = static_cast<uint16_t>(1 + (i + 1) * sliceCount);

            for (uint32_t j = 0; j < sliceCount; ++j)
            {
                const uint16_t nextJ = static_cast<uint16_t>((j + 1) % sliceCount);

                const uint16_t a = rowA + static_cast<uint16_t>(j);
                const uint16_t b = rowA + nextJ;
                const uint16_t c = rowB + static_cast<uint16_t>(j);
                const uint16_t d = rowB + nextJ;

                // Triangle 1: a -> b -> d
                indices.push_back(a);
                indices.push_back(b);
                indices.push_back(d);

                // Triangle 2: a -> d -> c
                indices.push_back(a);
                indices.push_back(d);
                indices.push_back(c);
            }
        }

        // Indices for bottom cap (connecting last ring to bottom pole)
        const uint16_t lastRowStart = static_cast<uint16_t>(1 + (stackCount - 2) * sliceCount);
        for (uint32_t j = 0; j < sliceCount; ++j)
        {
            const uint16_t curr = static_cast<uint16_t>(lastRowStart + j);
            const uint16_t next = static_cast<uint16_t>(lastRowStart + ((j + 1) % sliceCount));

            // Clockwise winding facing outward: curr, next, bottomPole
            indices.push_back(curr);
            indices.push_back(next);
            indices.push_back(bottomPoleIdx);
        }

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    namespace
    {
        void AddSolidBox(
            std::vector<Vertex>& vertices,
            std::vector<uint16_t>& indices,
            const Vec3& min,
            const Vec3& max,
            const Vec4& color
        )
        {
            const uint16_t baseIndex = static_cast<uint16_t>(vertices.size());

            const Vec3 normalFront( 0.0f,  0.0f,  1.0f);
            const Vec3 normalBack ( 0.0f,  0.0f, -1.0f);
            const Vec3 normalTop  ( 0.0f,  1.0f,  0.0f);
            const Vec3 normalBottom(0.0f, -1.0f,  0.0f);
            const Vec3 normalRight( 1.0f,  0.0f,  0.0f);
            const Vec3 normalLeft (-1.0f,  0.0f,  0.0f);

            // 24 vertices (4 per face) with outward-facing surface normals
            const Vertex boxVertices[24] = {
                // Front face (+Z)
                { Vec3(min.x, min.y, max.z), normalFront, color },
                { Vec3(min.x, max.y, max.z), normalFront, color },
                { Vec3(max.x, max.y, max.z), normalFront, color },
                { Vec3(max.x, min.y, max.z), normalFront, color },
                // Back face (-Z)
                { Vec3(max.x, min.y, min.z), normalBack,  color },
                { Vec3(max.x, max.y, min.z), normalBack,  color },
                { Vec3(min.x, max.y, min.z), normalBack,  color },
                { Vec3(min.x, min.y, min.z), normalBack,  color },
                // Top face (+Y)
                { Vec3(min.x, max.y, max.z), normalTop,   color },
                { Vec3(min.x, max.y, min.z), normalTop,   color },
                { Vec3(max.x, max.y, min.z), normalTop,   color },
                { Vec3(max.x, max.y, max.z), normalTop,   color },
                // Bottom face (-Y)
                { Vec3(min.x, min.y, min.z), normalBottom,color },
                { Vec3(min.x, min.y, max.z), normalBottom,color },
                { Vec3(max.x, min.y, max.z), normalBottom,color },
                { Vec3(max.x, min.y, min.z), normalBottom,color },
                // Right face (+X)
                { Vec3(max.x, min.y, max.z), normalRight, color },
                { Vec3(max.x, max.y, max.z), normalRight, color },
                { Vec3(max.x, max.y, min.z), normalRight, color },
                { Vec3(max.x, min.y, min.z), normalRight, color },
                // Left face (-X)
                { Vec3(min.x, min.y, min.z), normalLeft,  color },
                { Vec3(min.x, max.y, min.z), normalLeft,  color },
                { Vec3(min.x, max.y, max.z), normalLeft,  color },
                { Vec3(min.x, min.y, max.z), normalLeft,  color }
            };

            for (const auto& v : boxVertices)
            {
                vertices.push_back(v);
            }

            // Outward-facing clockwise winding order for DirectX Left-Handed screen space
            const uint16_t boxIndices[36] = {
                0,  2,  1,  0,  3,  2,  // Front (+Z)
                4,  6,  5,  4,  7,  6,  // Back (-Z)
                8, 10,  9,  8, 11, 10,  // Top (+Y)
                12, 14, 13, 12, 15, 14, // Bottom (-Y)
                16, 18, 17, 16, 19, 18, // Right (+X)
                20, 22, 21, 20, 23, 22  // Left (-X)
            };

            for (uint16_t idx : boxIndices)
            {
                indices.push_back(baseIndex + idx);
            }
        }
    }

    std::shared_ptr<Mesh> Mesh::CreateCoordinateAxes(
        ID3D12Device* device,
        float shaftLength,
        float shaftRadius,
        float tipLength,
        float tipRadius,
        const Vec4& colorX,
        const Vec4& colorY,
        const Vec4& colorZ
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("CoordinateAxes");

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;
        vertices.reserve(168);
        indices.reserve(252);

        // Origin hub (neutral medium-grey)
        const float hubR = shaftRadius * 1.25f;
        AddSolidBox(vertices, indices, Vec3(-hubR, -hubR, -hubR), Vec3(hubR, hubR, hubR), Vec4(0.50f, 0.50f, 0.50f, 1.0f));

        // Positive X Axis (Darker Red)
        AddSolidBox(vertices, indices, Vec3(hubR, -shaftRadius, -shaftRadius), Vec3(shaftLength, shaftRadius, shaftRadius), colorX);
        AddSolidBox(vertices, indices, Vec3(shaftLength, -tipRadius, -tipRadius), Vec3(shaftLength + tipLength, tipRadius, tipRadius), colorX);

        // Positive Y Axis (Darker Green)
        AddSolidBox(vertices, indices, Vec3(-shaftRadius, hubR, -shaftRadius), Vec3(shaftRadius, shaftLength, shaftRadius), colorY);
        AddSolidBox(vertices, indices, Vec3(-tipRadius, shaftLength, -tipRadius), Vec3(tipRadius, shaftLength + tipLength, tipRadius), colorY);

        // Positive Z Axis (Darker Blue)
        AddSolidBox(vertices, indices, Vec3(-shaftRadius, -shaftRadius, hubR), Vec3(shaftRadius, shaftRadius, shaftLength), colorZ);
        AddSolidBox(vertices, indices, Vec3(-tipRadius, -tipRadius, shaftLength), Vec3(tipRadius, tipRadius, shaftLength + tipLength), colorZ);

        mesh->Initialise(device, vertices, indices);
        return mesh;
    }

    std::shared_ptr<Mesh> Mesh::CreateWireframeBox(
        ID3D12Device* device,
        float size,
        float lineWidth,
        const Vec4& color,
        const Vec4& faceColor
    )
    {
        auto mesh = std::make_shared<Mesh>();
        mesh->SetName("WireframeBox");

        std::vector<Vertex> vertices;
        std::vector<uint16_t> indices;
        vertices.reserve(faceColor.w > 0.0f ? 296 : 288);
        indices.reserve(faceColor.w > 0.0f ? 456 : 432);

        const float h = size * 0.5f;
        const float t = std::max(lineWidth * 0.5f, 0.0001f);

        // Four edges parallel to the X axis
        AddSolidBox(vertices, indices, Vec3(-h - t, -h - t, -h - t), Vec3(h + t, -h + t, -h + t), color);
        AddSolidBox(vertices, indices, Vec3(-h - t, -h - t,  h - t), Vec3(h + t, -h + t,  h + t), color);
        AddSolidBox(vertices, indices, Vec3(-h - t,  h - t, -h - t), Vec3(h + t,  h + t, -h + t), color);
        AddSolidBox(vertices, indices, Vec3(-h - t,  h - t,  h - t), Vec3(h + t,  h + t,  h + t), color);

        // Four edges parallel to the Y axis
        AddSolidBox(vertices, indices, Vec3(-h - t, -h - t, -h - t), Vec3(-h + t, h + t, -h + t), color);
        AddSolidBox(vertices, indices, Vec3(-h - t, -h - t,  h - t), Vec3(-h + t, h + t,  h + t), color);
        AddSolidBox(vertices, indices, Vec3( h - t, -h - t, -h - t), Vec3( h + t, h + t, -h + t), color);
        AddSolidBox(vertices, indices, Vec3( h - t, -h - t,  h - t), Vec3( h + t, h + t,  h + t), color);

        // Four edges parallel to the Z axis
        AddSolidBox(vertices, indices, Vec3(-h - t, -h - t, -h - t), Vec3(-h + t, -h + t, h + t), color);
        AddSolidBox(vertices, indices, Vec3(-h - t,  h - t, -h - t), Vec3(-h + t,  h + t, h + t), color);
        AddSolidBox(vertices, indices, Vec3( h - t, -h - t, -h - t), Vec3( h + t, -h + t, h + t), color);
        AddSolidBox(vertices, indices, Vec3( h - t,  h - t, -h - t), Vec3( h + t,  h + t, h + t), color);

        // Horizontal planar boundary panes (top and bottom faces)
        if (faceColor.w > 0.0f)
        {
            auto addQuadFace = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, const Vec3& normal) {
                const auto base = static_cast<uint16_t>(vertices.size());
                vertices.push_back({ p0, normal, faceColor });
                vertices.push_back({ p1, normal, faceColor });
                vertices.push_back({ p2, normal, faceColor });
                vertices.push_back({ p3, normal, faceColor });

                // Outward-facing triangles (viewed from outside the cell)
                indices.push_back(base + 0);
                indices.push_back(base + 2);
                indices.push_back(base + 1);
                indices.push_back(base + 0);
                indices.push_back(base + 3);
                indices.push_back(base + 2);

                // Inward-facing triangles (viewed from inside the cell)
                indices.push_back(base + 0);
                indices.push_back(base + 1);
                indices.push_back(base + 2);
                indices.push_back(base + 0);
                indices.push_back(base + 2);
                indices.push_back(base + 3);
            };

            const Vec3 nTop   (0.0f,  1.0f, 0.0f);
            const Vec3 nBottom(0.0f, -1.0f, 0.0f);

            // Top (+Y) and bottom (-Y) horizontal boundary panes
            addQuadFace(Vec3(-h,  h,  h), Vec3(-h,  h, -h), Vec3(h,  h, -h), Vec3(h,  h,  h), nTop);
            addQuadFace(Vec3(-h, -h, -h), Vec3(-h, -h,  h), Vec3(h, -h,  h), Vec3(h, -h, -h), nBottom);
        }

        if (device)
        {
            mesh->Initialise(device, vertices, indices);
        }

        return mesh;
    }
}


