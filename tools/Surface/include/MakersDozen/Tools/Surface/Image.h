#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Surface {

/// Channels in an `RgbaImage` pixel.
inline constexpr std::size_t RGBA_CHANNELS = 4;

/// An 8-bit RGBA image, rows top to bottom, as glTF lays textures out: row 0 is texture coordinate v = 0.
struct RgbaImage {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    /// `m_width * m_height * RGBA_CHANNELS` bytes.
    std::vector<std::uint8_t> m_pixels;
};

/// A one-channel 16-bit image, rows as in `RgbaImage`, for data finer than 8 bits such as heights.
struct GreyImage {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    /// `m_width * m_height` values.
    std::vector<std::uint16_t> m_pixels;
};

/// A pixel in floating point, each channel in [0, 1].
using Colour = std::array<float, RGBA_CHANNELS>;

/// An image of `width` by `height` pixels, every pixel `fill`.
[[nodiscard]] RgbaImage makeImage(std::uint32_t width, std::uint32_t height, const Colour& fill);

/// Decodes a PNG or JPEG file's bytes to RGBA. Fails with `INVALID_DATA` when the bytes are neither.
[[nodiscard]] Common::ToolResult<RgbaImage> decodeImage(std::span<const std::byte> bytes);

/// Reads and decodes the PNG or JPEG file at `path`. Fails with `IO_FAILED` when it cannot be read and
/// `INVALID_DATA`, naming the file, when it is neither format.
[[nodiscard]] Common::ToolResult<RgbaImage> loadImage(const std::filesystem::path& path);

/// Decodes a PNG or JPEG file's bytes to one 16-bit channel: a 16-bit grey PNG keeps every bit, while 8-bit images
/// are widened and colour images mixed to grey. Fails with `INVALID_DATA` when the bytes are neither format.
[[nodiscard]] Common::ToolResult<GreyImage> decodeGreyImage(std::span<const std::byte> bytes);

/// Reads and decodes the PNG or JPEG file at `path` as `decodeGreyImage` does. Fails with `IO_FAILED` when it cannot
/// be read and `INVALID_DATA`, naming the file, when it is neither format.
[[nodiscard]] Common::ToolResult<GreyImage> loadGreyImage(const std::filesystem::path& path);

/// Encodes `image` as a PNG file's bytes. Fails with `INVALID_ARGUMENT` when the image is empty or its pixel count
/// disagrees with its size.
[[nodiscard]] Common::ToolResult<std::vector<std::byte>> encodePng(const RgbaImage& image);

/// The pixel at (`x`, `y`), which must lie inside the image.
[[nodiscard]] Colour pixel(const RgbaImage& image, std::uint32_t x, std::uint32_t y);

/// Writes `colour`, each channel clamped to [0, 1] and rounded, to the pixel at (`x`, `y`) inside the image.
void setPixel(RgbaImage& image, std::uint32_t x, std::uint32_t y, const Colour& colour);

/// The image at texture coordinates (`u`, `v`), filtered bilinearly between pixel centres, coordinates clamped to
/// the image's edges.
[[nodiscard]] Colour sampleBilinear(const RgbaImage& image, float u, float v);

/// The non-empty `image` at texture coordinates (`u`, `v`) in [0, 1], filtered bilinearly between pixel centres.
/// With `wrap` the coordinates wrap around the edges, so that the image repeats as a tile; without it they are clamped
/// to the edges.
[[nodiscard]] double sampleGrey(const GreyImage& image, double u, double v, bool wrap);

/// `value` (an sRGB-encoded channel in [0, 1]) in linear light.
[[nodiscard]] float srgbToLinear(float value) noexcept;

/// `value` (a linear channel in [0, 1]) sRGB-encoded.
[[nodiscard]] float linearToSrgb(float value) noexcept;

}  // namespace MakersDozen::Tools::Surface
