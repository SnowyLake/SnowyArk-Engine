#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace SnowyArk
{

struct ImageData
{
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<std::byte> pixels;

    /// Loads an image as tightly packed RGBA8 rows, top row first.
    /// Accepts native filesystem paths. Missing, empty, oversized, or undecodable files throw.
    static ImageData Load(const std::filesystem::path& path);
};

}
