#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace MakersDozen::Creator {

/// An image of 8 bit red, green, blue and alpha, first row first.
struct ColourImage {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    std::vector<std::uint8_t> m_texels{};
};

/// Decodes a JPEG or PNG file. Returns `std::nullopt`, after logging the reason, when it is neither.
[[nodiscard]] std::optional<ColourImage> decodeImage(std::span<const std::byte> file);

/// The mip levels below `image`, each half the size of the one before, down to one texel. Colours are averaged as
/// light when `encoded` says they are sRGB.
[[nodiscard]] std::vector<ColourImage> mipLevels(const ColourImage& image, bool encoded);

}  // namespace MakersDozen::Creator
