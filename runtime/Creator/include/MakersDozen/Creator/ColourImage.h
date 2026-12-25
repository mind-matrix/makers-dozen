#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// An image of 8 bit red, green, blue and alpha, first row first.
struct ColourImage {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    std::vector<std::uint8_t> m_texels{};
};

/// The linear red, green and blue of 0xRRGGBB, encoded as sRGB.
[[nodiscard]] Junk::Core::Vec3 linearColour(std::uint32_t colour) noexcept;

/// Multiplies the colours of `image`, encoded as sRGB, by its alpha, as light, so that where it covers nothing it also
/// adds nothing.
void premultiply(ColourImage& image);

/// `image` at half its width and height, though at least one texel. Colours are averaged as light when `encoded` says
/// they are sRGB.
[[nodiscard]] ColourImage halved(const ColourImage& image, bool encoded);

/// Decodes a JPEG or PNG file. Returns `std::nullopt`, after logging the reason, when it is neither.
[[nodiscard]] std::optional<ColourImage> decodeImage(std::span<const std::byte> file);

/// What `decodeImage` returns, `halved` until it is no higher than `highest` texels, which must not be 0.
[[nodiscard]] std::optional<ColourImage>
decodeImage(std::span<const std::byte> file, std::uint32_t highest, bool encoded);

/// The mip levels below `image`, each `halved` from the one before, down to one texel.
[[nodiscard]] std::vector<ColourImage> mipLevels(const ColourImage& image, bool encoded);

}  // namespace MakersDozen::Creator
