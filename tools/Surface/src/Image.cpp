#include "MakersDozen/Tools/Surface/Image.h"

#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr float CHANNEL_MAX = 255.0f;
constexpr double GREY_MAX = 65535.0;
constexpr float SRGB_LINEAR_LIMIT = 0.04045f;
constexpr float LINEAR_SRGB_LIMIT = 0.0031308f;
constexpr float SRGB_LINEAR_SLOPE = 12.92f;
constexpr float SRGB_OFFSET = 0.055f;
constexpr float SRGB_SCALE = 1.055f;
constexpr float SRGB_GAMMA = 2.4f;

using Common::ToolErrorCode;
using Common::ToolResult;

std::size_t pixelOffset(const RgbaImage& image, std::uint32_t x, std::uint32_t y) {
    return (static_cast<std::size_t>(y) * image.m_width + x) * RGBA_CHANNELS;
}

struct GreyIndex {
    std::uint32_t m_first = 0;
    std::uint32_t m_second = 0;
    double m_fraction = 0.0;
};

GreyIndex greyIndex(double coordinate, std::uint32_t size, bool wrap) {
    const double position = coordinate * static_cast<double>(size) - 0.5;
    if (wrap) {
        const double first = std::floor(position);
        const double cell = first - static_cast<double>(size) * std::floor(first / static_cast<double>(size));
        const auto index = std::min(static_cast<std::uint32_t>(cell), size - 1);
        return GreyIndex{index, (index + 1) % size, position - first};
    }
    const double clamped = std::clamp(position, 0.0, static_cast<double>(size - 1));
    const auto index = static_cast<std::uint32_t>(clamped);
    return GreyIndex{index, std::min(index + 1, size - 1), clamped - static_cast<double>(index)};
}

void appendBytes(void* context, void* data, int size) {
    auto& bytes = *static_cast<std::vector<std::byte>*>(context);
    const auto* first = static_cast<const std::byte*>(data);
    bytes.insert(bytes.end(), first, first + size);
}

}  // namespace

RgbaImage makeImage(std::uint32_t width, std::uint32_t height, const Colour& fill) {
    RgbaImage image;
    image.m_width = width;
    image.m_height = height;
    image.m_pixels.resize(static_cast<std::size_t>(width) * height * RGBA_CHANNELS);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            setPixel(image, x, y, fill);
        }
    }
    return image;
}

ToolResult<RgbaImage> decodeImage(std::span<const std::byte> bytes) {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return Common::toolFailure<RgbaImage>(ToolErrorCode::INVALID_DATA, "the image is empty or too large");
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* decoded = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(bytes.data()),
        static_cast<int>(bytes.size()),
        &width,
        &height,
        &channels,
        static_cast<int>(RGBA_CHANNELS));
    if (decoded == nullptr) {
        return Common::toolFailure<RgbaImage>(
            ToolErrorCode::INVALID_DATA, std::string("the image is not a PNG or JPEG file: ") + stbi_failure_reason());
    }
    RgbaImage image;
    image.m_width = static_cast<std::uint32_t>(width);
    image.m_height = static_cast<std::uint32_t>(height);
    image.m_pixels.assign(
        decoded, decoded + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * RGBA_CHANNELS);
    stbi_image_free(decoded);
    return ToolResult<RgbaImage>::success(std::move(image));
}

ToolResult<RgbaImage> loadImage(const std::filesystem::path& path) {
    ToolResult<std::vector<std::byte>> bytes = Common::readFileBytes(path);
    if (!bytes) {
        return ToolResult<RgbaImage>::failure(bytes.error());
    }
    ToolResult<RgbaImage> image = decodeImage(bytes.value());
    if (!image) {
        return Common::toolFailure<RgbaImage>(image.error().m_code, path.string() + ": " + image.error().m_message);
    }
    return image;
}

ToolResult<GreyImage> decodeGreyImage(std::span<const std::byte> bytes) {
    if (bytes.empty() || bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return Common::toolFailure<GreyImage>(ToolErrorCode::INVALID_DATA, "the image is empty or too large");
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_us* decoded = stbi_load_16_from_memory(
        reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &width, &height, &channels, 1);
    if (decoded == nullptr) {
        return Common::toolFailure<GreyImage>(
            ToolErrorCode::INVALID_DATA, std::string("the image is not a PNG or JPEG file: ") + stbi_failure_reason());
    }
    GreyImage image;
    image.m_width = static_cast<std::uint32_t>(width);
    image.m_height = static_cast<std::uint32_t>(height);
    image.m_pixels.assign(decoded, decoded + static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    stbi_image_free(decoded);
    return ToolResult<GreyImage>::success(std::move(image));
}

ToolResult<GreyImage> loadGreyImage(const std::filesystem::path& path) {
    ToolResult<std::vector<std::byte>> bytes = Common::readFileBytes(path);
    if (!bytes) {
        return ToolResult<GreyImage>::failure(bytes.error());
    }
    ToolResult<GreyImage> image = decodeGreyImage(bytes.value());
    if (!image) {
        return Common::toolFailure<GreyImage>(image.error().m_code, path.string() + ": " + image.error().m_message);
    }
    return image;
}

ToolResult<std::vector<std::byte>> encodePng(const RgbaImage& image) {
    if (image.m_width == 0 || image.m_height == 0 ||
        image.m_pixels.size() != static_cast<std::size_t>(image.m_width) * image.m_height * RGBA_CHANNELS) {
        return Common::toolFailure<std::vector<std::byte>>(
            ToolErrorCode::INVALID_ARGUMENT, "the image is empty or its pixels disagree with its size");
    }
    std::vector<std::byte> bytes;
    const int written = stbi_write_png_to_func(
        appendBytes,
        &bytes,
        static_cast<int>(image.m_width),
        static_cast<int>(image.m_height),
        static_cast<int>(RGBA_CHANNELS),
        image.m_pixels.data(),
        static_cast<int>(image.m_width * RGBA_CHANNELS));
    if (written == 0) {
        return Common::toolFailure<std::vector<std::byte>>(ToolErrorCode::INVALID_ARGUMENT, "the PNG encoder failed");
    }
    return ToolResult<std::vector<std::byte>>::success(std::move(bytes));
}

Colour pixel(const RgbaImage& image, std::uint32_t x, std::uint32_t y) {
    const std::size_t offset = pixelOffset(image, x, y);
    Colour colour{};
    for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
        colour[channel] = static_cast<float>(image.m_pixels[offset + channel]) / CHANNEL_MAX;
    }
    return colour;
}

void setPixel(RgbaImage& image, std::uint32_t x, std::uint32_t y, const Colour& colour) {
    const std::size_t offset = pixelOffset(image, x, y);
    for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
        const float scaled = std::round(std::clamp(colour[channel], 0.0f, 1.0f) * CHANNEL_MAX);
        image.m_pixels[offset + channel] = static_cast<std::uint8_t>(scaled);
    }
}

Colour sampleBilinear(const RgbaImage& image, float u, float v) {
    const float x =
        std::clamp(u * static_cast<float>(image.m_width) - 0.5f, 0.0f, static_cast<float>(image.m_width - 1));
    const float y =
        std::clamp(v * static_cast<float>(image.m_height) - 0.5f, 0.0f, static_cast<float>(image.m_height - 1));
    const auto x0 = static_cast<std::uint32_t>(x);
    const auto y0 = static_cast<std::uint32_t>(y);
    const std::uint32_t x1 = std::min(x0 + 1, image.m_width - 1);
    const std::uint32_t y1 = std::min(y0 + 1, image.m_height - 1);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);
    const Colour c00 = pixel(image, x0, y0);
    const Colour c10 = pixel(image, x1, y0);
    const Colour c01 = pixel(image, x0, y1);
    const Colour c11 = pixel(image, x1, y1);
    Colour colour{};
    for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
        const float top = c00[channel] + (c10[channel] - c00[channel]) * fx;
        const float bottom = c01[channel] + (c11[channel] - c01[channel]) * fx;
        colour[channel] = top + (bottom - top) * fy;
    }
    return colour;
}

double sampleGrey(const GreyImage& image, double u, double v, bool wrap) {
    const GreyIndex x = greyIndex(u, image.m_width, wrap);
    const GreyIndex y = greyIndex(v, image.m_height, wrap);
    const auto at = [&image](std::uint32_t column, std::uint32_t row) {
        return static_cast<double>(image.m_pixels[static_cast<std::size_t>(row) * image.m_width + column]) / GREY_MAX;
    };
    const double top = at(x.m_first, y.m_first) + (at(x.m_second, y.m_first) - at(x.m_first, y.m_first)) * x.m_fraction;
    const double bottom =
        at(x.m_first, y.m_second) + (at(x.m_second, y.m_second) - at(x.m_first, y.m_second)) * x.m_fraction;
    return top + (bottom - top) * y.m_fraction;
}

float srgbToLinear(float value) noexcept {
    if (value <= SRGB_LINEAR_LIMIT) {
        return value / SRGB_LINEAR_SLOPE;
    }
    return std::pow((value + SRGB_OFFSET) / SRGB_SCALE, SRGB_GAMMA);
}

float linearToSrgb(float value) noexcept {
    if (value <= LINEAR_SRGB_LIMIT) {
        return value * SRGB_LINEAR_SLOPE;
    }
    return SRGB_SCALE * std::pow(value, 1.0f / SRGB_GAMMA) - SRGB_OFFSET;
}

}  // namespace MakersDozen::Tools::Surface
