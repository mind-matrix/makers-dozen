#include "MakersDozen/Export/ImageFile.h"

#include <stb_image_write.h>

#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"

namespace MakersDozen::Export {

namespace {

constexpr std::string_view TAG = "Export";
constexpr std::size_t CHANNELS = 4;

void append(void* file, void* data, int size) {
    const std::span bytes(static_cast<const std::byte*>(data), static_cast<std::size_t>(size));
    auto& out = *static_cast<std::vector<std::byte>*>(file);
    out.insert(out.end(), bytes.begin(), bytes.end());
}

bool areWhole(const Texels& texels) {
    const std::size_t row = std::size_t{texels.m_width} * CHANNELS;
    return texels.m_width > 0 && texels.m_height > 0 && texels.m_bytesPerRow >= row &&
           texels.m_bytes.size() >= texels.m_bytesPerRow * (texels.m_height - 1) + row;
}

std::vector<std::byte> tight(const Texels& texels) {
    const std::size_t row = std::size_t{texels.m_width} * CHANNELS;
    std::vector<std::byte> rows;
    rows.reserve(row * texels.m_height);
    for (std::size_t y = 0; y < texels.m_height; ++y) {
        const std::span<const std::byte> source = texels.m_bytes.subspan(y * texels.m_bytesPerRow, row);
        rows.insert(rows.end(), source.begin(), source.end());
    }
    return rows;
}

template <typename Encode>
Image encoded(std::string name, Image::Kind kind, const Texels& texels, const Encode& encode) {
    Image image{.m_name = std::move(name), .m_kind = kind, .m_width = texels.m_width, .m_height = texels.m_height};
    if (!areWhole(texels) || encode(tight(texels), image.m_file) == 0) {
        JUNK_LOG_ERROR(TAG, "encodeImageFailed: name=", image.m_name);
        image.m_file.clear();
    }
    return image;
}

}  // namespace

Image jpegOf(std::string name, const Texels& texels, int quality) {
    return encoded(
        std::move(name),
        Image::Kind::JPEG,
        texels,
        [&](const std::vector<std::byte>& rows, std::vector<std::byte>& out) {
            return stbi_write_jpg_to_func(
                append,
                &out,
                static_cast<int>(texels.m_width),
                static_cast<int>(texels.m_height),
                static_cast<int>(CHANNELS),
                rows.data(),
                quality);
        });
}

Image pngOf(std::string name, const Texels& texels) {
    return encoded(
        std::move(name),
        Image::Kind::PNG,
        texels,
        [&](const std::vector<std::byte>& rows, std::vector<std::byte>& out) {
            return stbi_write_png_to_func(
                append,
                &out,
                static_cast<int>(texels.m_width),
                static_cast<int>(texels.m_height),
                static_cast<int>(CHANNELS),
                rows.data(),
                static_cast<int>(texels.m_width * CHANNELS));
        });
}

}  // namespace MakersDozen::Export
