#include "MakersDozen/Creator/ColourImage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "stb_image.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t CHANNELS = 4;
constexpr std::size_t LEVELS = 256;
constexpr std::size_t LIGHT_STEPS = 4096;

const std::array<float, LEVELS>& lightTable() {
    static const std::array<float, LEVELS> TABLE = [] {
        std::array<float, LEVELS> table{};
        for (std::size_t level = 0; level < LEVELS; ++level) {
            const float value = static_cast<float>(level) / 255.0f;
            table[level] = value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        }
        return table;
    }();
    return TABLE;
}

std::uint8_t encodeLight(float light) {
    const float value = light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

const std::array<std::uint8_t, LIGHT_STEPS>& encodeTable() {
    static const std::array<std::uint8_t, LIGHT_STEPS> TABLE = [] {
        std::array<std::uint8_t, LIGHT_STEPS> table{};
        for (std::size_t step = 0; step < LIGHT_STEPS; ++step) {
            const float root = static_cast<float>(step) / static_cast<float>(LIGHT_STEPS - 1);
            table[step] = encodeLight(root * root);
        }
        return table;
    }();
    return TABLE;
}

}  // namespace

std::optional<ColourImage> decodeImage(std::span<const std::byte> file) {
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* texels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(file.data()),
        static_cast<int>(file.size()),
        &width,
        &height,
        &channels,
        static_cast<int>(CHANNELS));
    if (texels == nullptr) {
        JUNK_LOG_ERROR(TAG, "decodeImageFailed: reason=", std::string_view(stbi_failure_reason()));
        return std::nullopt;
    }
    ColourImage image{
        .m_width = static_cast<std::uint32_t>(width), .m_height = static_cast<std::uint32_t>(height), .m_texels = {}};
    image.m_texels.assign(
        texels, texels + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * CHANNELS);
    stbi_image_free(texels);
    return image;
}

Junk::Core::Vec3 linearColour(std::uint32_t colour) noexcept {
    const std::array<float, LEVELS>& light = lightTable();
    return {light[colour >> 16u & 0xFFu], light[colour >> 8u & 0xFFu], light[colour & 0xFFu]};
}

void premultiply(ColourImage& image) {
    const std::array<float, LEVELS>& light = lightTable();
    for (std::size_t at = 0; at + CHANNELS <= image.m_texels.size(); at += CHANNELS) {
        const std::uint8_t alpha = image.m_texels[at + CHANNELS - 1];
        for (std::size_t channel = 0; channel + 1 < CHANNELS && alpha < LEVELS - 1; ++channel) {
            std::uint8_t& texel = image.m_texels[at + channel];
            texel = encodeLight(light[texel] * static_cast<float>(alpha) / 255.0f);
        }
    }
}

ColourImage halved(const ColourImage& image, bool encoded) {
    const std::array<float, LEVELS>& light = lightTable();
    const std::array<std::uint8_t, LIGHT_STEPS>& encode = encodeTable();
    ColourImage half{
        .m_width = std::max(image.m_width / 2, 1u), .m_height = std::max(image.m_height / 2, 1u), .m_texels = {}};
    half.m_texels.resize(static_cast<std::size_t>(half.m_width) * half.m_height * CHANNELS);
    for (std::uint32_t y = 0; y < half.m_height; ++y) {
        const std::uint32_t y0 = std::min(y * 2, image.m_height - 1);
        const std::uint32_t y1 = std::min(y * 2 + 1, image.m_height - 1);
        for (std::uint32_t x = 0; x < half.m_width; ++x) {
            const std::uint32_t x0 = std::min(x * 2, image.m_width - 1);
            const std::uint32_t x1 = std::min(x * 2 + 1, image.m_width - 1);
            const auto texel = [&](std::uint32_t atX, std::uint32_t atY) {
                return image.m_texels.data() + (static_cast<std::size_t>(atY) * image.m_width + atX) * CHANNELS;
            };
            const std::array corners{texel(x0, y0), texel(x1, y0), texel(x0, y1), texel(x1, y1)};
            std::uint8_t* out = half.m_texels.data() + (static_cast<std::size_t>(y) * half.m_width + x) * CHANNELS;
            for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
                if (encoded && channel < 3) {
                    const float mean = 0.25f * (light[corners[0][channel]] + light[corners[1][channel]] +
                                                light[corners[2][channel]] + light[corners[3][channel]]);
                    out[channel] =
                        encode[static_cast<std::size_t>(std::sqrt(mean) * static_cast<float>(LIGHT_STEPS - 1) + 0.5f)];
                } else {
                    const std::uint32_t sum = static_cast<std::uint32_t>(corners[0][channel]) + corners[1][channel] +
                                              corners[2][channel] + corners[3][channel];
                    out[channel] = static_cast<std::uint8_t>((sum + 2) / 4);
                }
            }
        }
    }
    return half;
}

std::optional<ColourImage> decodeImage(std::span<const std::byte> file, std::uint32_t highest, bool encoded) {
    std::optional<ColourImage> image = decodeImage(file);
    while (image.has_value() && image->m_height > highest) {
        image = halved(*image, encoded);
    }
    return image;
}

std::vector<ColourImage> mipLevels(const ColourImage& image, bool encoded) {
    std::vector<ColourImage> levels;
    const ColourImage* above = &image;
    while (above->m_width > 1 || above->m_height > 1) {
        levels.push_back(halved(*above, encoded));
        above = &levels.back();
    }
    return levels;
}

}  // namespace MakersDozen::Creator
