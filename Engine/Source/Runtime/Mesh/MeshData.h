#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace SnowyArk
{

struct MeshVertex
{
    glm::vec3 position { 0.0f };
    glm::vec3 color { 1.0f };
    glm::vec2 uv { 0.0f };

    bool operator==(const MeshVertex&) const = default;
};

static_assert(sizeof(MeshVertex) == 32, "Vertex input requires tightly packed float3/float3/float2 attributes.");

struct MeshData
{
private:
    struct VertexHash
    {
        std::size_t operator()(const MeshVertex& vertex) const;
    };

public:
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;

    /// Loads a textured OBJ through a native filesystem path, triangulates all shapes and deduplicates exact output vertices.
    /// Requires finite positions and UVs on every triangle corner; flips V for top-row-first images and sets color to white.
    /// Ignores normals, materials, points and lines; does not open MTL files. Empty/invalid meshes and counts beyond UInt32 throw.
    static MeshData LoadObj(const std::filesystem::path& path);
};

}
