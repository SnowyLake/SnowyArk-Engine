#include <Runtime/Texture/ImageData.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

ImageData ImageData::Load(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        Log::Fatal("Failed to open image: {}", path.string());
    }
    const auto fileSize = file.tellg();
    if (fileSize <= 0 || fileSize > (std::numeric_limits<int>::max)())
    {
        Log::Fatal("Image file is empty, unreadable, or exceeds the decoder's INT_MAX byte limit: {}", path.string());
    }
    const auto size = static_cast<int>(fileSize);
    std::vector<stbi_uc> encoded(static_cast<std::size_t>(size));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(encoded.data()), size))
    {
        Log::Fatal("Failed to read image: {}", path.string());
    }

    int width = 0;
    int height = 0;
    int channels = 0;
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> decoded(stbi_load_from_memory(encoded.data(), size, &width, &height, &channels, STBI_rgb_alpha), &stbi_image_free);
    if (!decoded || width <= 0 || height <= 0)
    {
        Log::Fatal("Failed to decode image: {}", path.string());
    }
    const uint64_t texelCount = static_cast<uint64_t>(width) * static_cast<uint64_t>(height);
    if (texelCount > (std::numeric_limits<std::size_t>::max)() / 4)
    {
        Log::Fatal("Decoded image byte count exceeds size_t: {}", path.string());
    }
    ImageData result { .width = static_cast<uint32_t>(width), .height = static_cast<uint32_t>(height), .pixels = std::vector<std::byte>(static_cast<std::size_t>(texelCount * 4)) };
    std::memcpy(result.pixels.data(), decoded.get(), result.pixels.size());
    return result;
}

}
