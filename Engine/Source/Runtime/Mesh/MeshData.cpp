#include <Runtime/Mesh/MeshData.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>

#include <tiny_obj_loader.h>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

std::size_t MeshData::VertexHash::operator()(const MeshVertex& vertex) const
{
    std::size_t result = 0;
    const auto combine = [&](const float value) { result ^= std::hash<float> {}(value) + 0x9e3779b9u + (result << 6) + (result >> 2); };
    for (const auto value : vertex.position)
    {
        combine(value);
    }
    for (const auto value : vertex.uv)
    {
        combine(value);
    }
    return result;
}

MeshData MeshData::LoadObj(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        Log::Fatal("Failed to open OBJ: {}", path.string());
    }
    const auto fileSize = file.tellg();
    if (fileSize <= 0 || fileSize > (std::numeric_limits<int>::max)())
    {
        Log::Fatal("OBJ is empty, unreadable or exceeds the INT_MAX byte limit: {}", path.string());
    }
    std::string text(static_cast<std::size_t>(fileSize), '\0');
    file.seekg(0);
    if (!file.read(text.data(), static_cast<std::streamsize>(text.size())))
    {
        Log::Fatal("Failed to read OBJ: {}", path.string());
    }
    tinyobj::ObjReaderConfig config;
    config.triangulate = true;
    config.vertex_color = false;
    tinyobj::ObjReader reader;
    // String parsing never follows mtllib paths; the render pass supplies its texture explicitly.
    if (!reader.ParseFromString(text, {}, config))
    {
        Log::Fatal("Failed to parse OBJ: {}: {}", path.string(), reader.Error());
    }
    if (!reader.Warning().empty())
    {
        Log::Warning("OBJ parser warning for {}: {}", path.string(), reader.Warning());
    }
    const auto& attributes = reader.GetAttrib();
    MeshData result;
    std::unordered_map<MeshVertex, uint32_t, VertexHash> uniqueVertices;
    constexpr auto maxCount = (std::numeric_limits<uint32_t>::max)();
    for (const auto& shape : reader.GetShapes())
    {
        if (std::ranges::any_of(shape.mesh.num_face_vertices, [](const auto count) { return count != 3; }) || shape.mesh.num_face_vertices.size() != shape.mesh.indices.size() / 3 ||
            shape.mesh.indices.size() % 3 != 0)
        {
            Log::Fatal("OBJ contains a face that could not be triangulated: {}", path.string());
        }
        if (shape.mesh.indices.size() > maxCount - result.indices.size() || shape.mesh.indices.size() > result.indices.max_size() - result.indices.size())
        {
            Log::Fatal("OBJ index count exceeds UInt32 draw limits: {}", path.string());
        }
        for (const auto& index : shape.mesh.indices)
        {
            if (index.vertex_index < 0 || static_cast<std::size_t>(index.vertex_index) >= attributes.vertices.size() / 3 || index.texcoord_index < 0 ||
                static_cast<std::size_t>(index.texcoord_index) >= attributes.texcoords.size() / 2)
            {
                Log::Fatal("OBJ triangle requires valid position and UV indices: {}", path.string());
            }
            const auto position = static_cast<std::size_t>(index.vertex_index) * 3;
            const auto uv = static_cast<std::size_t>(index.texcoord_index) * 2;
            MeshVertex vertex {
                .position = { attributes.vertices[position], attributes.vertices[position + 1], attributes.vertices[position + 2] },
                .uv = { attributes.texcoords[uv], 1.0f - attributes.texcoords[uv + 1] },
            };
            if (std::ranges::any_of(vertex.position, [](const float value) { return !std::isfinite(value); }) ||
                std::ranges::any_of(vertex.uv, [](const float value) { return !std::isfinite(value); }))
            {
                Log::Fatal("OBJ positions and UVs must be finite: {}", path.string());
            }
            const auto found = uniqueVertices.find(vertex);
            if (found != uniqueVertices.end())
            {
                result.indices.push_back(found->second);
                continue;
            }
            if (result.vertices.size() >= maxCount || result.vertices.size() >= result.vertices.max_size())
            {
                Log::Fatal("OBJ vertex count exceeds supported storage: {}", path.string());
            }
            const auto vertexIndex = static_cast<uint32_t>(result.vertices.size());
            result.vertices.push_back(vertex);
            uniqueVertices.emplace(vertex, vertexIndex);
            result.indices.push_back(vertexIndex);
        }
    }
    if (result.indices.empty())
    {
        Log::Fatal("OBJ contains no textured triangles: {}", path.string());
    }
    return result;
}

}
