#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <TestRunner.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <Runtime/Core/Path.h>
#include <Runtime/Mesh/MeshData.h>

namespace SnowyArk
{

void TestRunner::RunMeshChecks()
{
    constexpr MeshVertex vertex { .position = { 1, 2, 3 }, .color = { 0.25f, 0.5f, 0.75f }, .uv = { -0.5f, 2 } };
    constexpr float expected[] { 1, 2, 3, 0.25f, 0.5f, 0.75f, -0.5f, 2 };
    Require(std::ranges::equal(std::as_bytes(std::span { &vertex, 1 }), std::as_bytes(std::span { expected })), "GLM vertex bytes preserve the 32-byte position/color/UV layout");
    const MeshVertex defaults;
    Require(defaults.position == glm::vec3(0) && defaults.color == glm::vec3(1) && defaults.uv == glm::vec2(0), "Default vertex has zero position/UV and white color");
    ShaderProbeDir probe;
    Require(CreateUniqueProbeDir(probe), "Exclusive OBJ probe directory can be created");
    if (probe.directory.empty())
    {
        return;
    }
    const auto path = probe.directory / L"\u6A21\u578B.obj";
    const auto write = [&](const std::string_view text)
    {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        Require(static_cast<bool>(file), "OBJ fixture is written through a native path");
    };
    constexpr std::string_view triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nf 1/1 2/2 3/3\n";
    RequireThrows([&] { MeshData::LoadObj(path); }, "Missing OBJ throws");
    write("");
    RequireThrows([&] { MeshData::LoadObj(path); }, "Empty OBJ throws");
    write("invalid content\n");
    RequireThrows([&] { MeshData::LoadObj(path); }, "OBJ with no geometry throws");
    write(triangle);
    const auto basic = MeshData::LoadObj(path);
    Require(basic.vertices.size() == 3 && basic.indices == std::vector<uint32_t> { 0, 1, 2 }, "Triangle preserves winding and first-use order");
    if (basic.vertices.size() == 3)
    {
        Require(basic.vertices[1].position == glm::vec3(1, 0, 0), "OBJ positions remain unchanged");
        Require(basic.vertices[0].uv == glm::vec2(0, 1) && basic.vertices[2].uv == glm::vec2(0, 0), "OBJ V flips once for top-row-first images");
        Require(std::ranges::all_of(basic.vertices, [](const MeshVertex& vertex) { return vertex.color == glm::vec3(1); }), "Imported vertex colors are white");
    }
    write(std::string(triangle) + "v -0 0 0\nvt -0 0\no second\nf 4/4 2/2 3/3\n");
    const auto duplicate = MeshData::LoadObj(path);
    Require(duplicate.vertices.size() == 3 && duplicate.indices == std::vector<uint32_t> { 0, 1, 2, 0, 1, 2 }, "Equal values across shapes and source indices deduplicate, including signed zero");
    write(std::string(triangle) + "vt 2 -1\nf 1/4 2/2 3/3\n");
    const auto seam = MeshData::LoadObj(path);
    Require(seam.vertices.size() == 4 && seam.indices == std::vector<uint32_t> { 0, 1, 2, 3, 1, 2 }, "UV seams retain distinct vertices");
    if (seam.vertices.size() == 4)
    {
        Require(seam.vertices[3].uv == glm::vec2(2, 2), "UVs outside zero-to-one are not clamped");
    }
    write("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf -4/-4 -3/-3 -2/-2 -1/-1\n");
    const auto quad = MeshData::LoadObj(path);
    Require(quad.vertices.size() == 4 && quad.indices.size() == 6, "Negative indices and a quad triangulate");
    float twiceArea = 0;
    for (std::size_t index = 0; index + 2 < quad.indices.size(); index += 3)
    {
        const auto& a = quad.vertices.at(quad.indices[index]).position;
        const auto& b = quad.vertices.at(quad.indices[index + 1]).position;
        const auto& c = quad.vertices.at(quad.indices[index + 2]).position;
        const float cross = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        Require(cross > 0, "Triangulation preserves winding");
        twiceArea += cross;
    }
    Require(twiceArea == 2, "Triangulated quad covers the original area");
    write("mtllib absent.mtl\nusemtl ignored\n" + std::string(triangle) + "p 1\nl 1 2\n");
    Require(MeshData::LoadObj(path).indices.size() == 3, "Missing material files and unused point/line primitives do not prevent textured geometry");
    constexpr std::string_view invalid[] {
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n",
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/2 3/1\n",
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 99/1\n",
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 0/1 2/1 3/1\n",
        "v 0 0 0\nvt 0 0\nf -2/1 -2/1 -2/1\n",
        "v 1e100 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nf 1/1 2/1 3/1\n",
        "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 1e100 0\nf 1/1 2/1 3/1\n",
        "v 0 0 0\nv 1 0 0\nl 1 2\n",
    };
    for (const auto text : invalid)
    {
        write(text);
        RequireThrows([&] { MeshData::LoadObj(path); }, "OBJ rejects missing UVs, invalid indices, non-finite attributes or absent triangles");
    }
    constexpr uint32_t vertexCount = 65538;
    {
        std::ofstream file(path);
        file << "vt 0 0\n";
        for (uint32_t index = 0; index < vertexCount; ++index)
        {
            file << "v " << index / 3 << ' ' << (index % 3 == 1 ? 1 : 0) << ' ' << (index % 3 == 2 ? 1 : 0) << '\n';
        }
        for (uint32_t index = 1; index <= vertexCount; index += 3)
        {
            file << "f " << index << "/1 " << index + 1 << "/1 " << index + 2 << "/1\n";
        }
        Require(static_cast<bool>(file), "Large OBJ fixture is written");
    }
    const auto large = MeshData::LoadObj(path);
    Require(large.vertices.size() == vertexCount && large.indices.size() == vertexCount && large.indices.back() == vertexCount - 1, "Mesh indices retain values above UInt16 range");
    const auto model = MeshData::LoadObj(Path::ExecutableDirectory() / "Models/VikingRoom.obj");
    Require(!model.indices.empty() && model.indices.size() % 3 == 0 && model.vertices.size() < model.indices.size(), "Deployed tutorial OBJ loads and deduplicates");
    Require(std::ranges::all_of(model.indices, [&](const uint32_t index) { return index < model.vertices.size(); }), "Every tutorial model index addresses a vertex");
}

}
