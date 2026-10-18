#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace SnowyArk
{

struct MeshVertex
{
    std::array<float, 3> position {};
    std::array<float, 3> color { 1.0f, 1.0f, 1.0f };
    std::array<float, 2> uv {};

    bool operator==(const MeshVertex&) const = default;
};

struct MeshData
{
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;

    /// Loads a textured OBJ through a native filesystem path, triangulates all shapes and deduplicates exact output vertices.
    /// Requires finite positions and UVs on every triangle corner; flips V for top-row-first images and sets color to white.
    /// Ignores normals, materials, points and lines; does not open MTL files. Empty/invalid meshes and counts beyond UInt32 throw.
    static MeshData LoadObj(const std::filesystem::path& path);

private:
    struct VertexHash
    {
        std::size_t operator()(const MeshVertex& vertex) const;
    };
};

}
