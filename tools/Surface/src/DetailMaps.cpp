#include "MakersDozen/Tools/Surface/DetailMaps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr float FLOW_BLUR_SHARE = 1.0f / 64.0f;
constexpr float SMALLEST_STRUCTURE = 1.0e-8f;
constexpr Colour FLAT_NORMAL{0.5f, 0.5f, 1.0f, 1.0f};
constexpr float LUMA_RED = 0.2126f;
constexpr float LUMA_GREEN = 0.7152f;
constexpr float LUMA_BLUE = 0.0722f;
constexpr std::uint32_t WEAVE_PERIOD = 2;

std::vector<float> weightedBrightness(const RgbaImage& texture, std::uint32_t size) {
    std::vector<float> brightness(static_cast<std::size_t>(size) * size, 0.0f);
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const Colour colour = sampleBilinear(
                texture,
                (static_cast<float>(x) + 0.5f) / static_cast<float>(size),
                (static_cast<float>(y) + 0.5f) / static_cast<float>(size));
            brightness[static_cast<std::size_t>(y) * size + x] =
                (LUMA_RED * colour[0] + LUMA_GREEN * colour[1] + LUMA_BLUE * colour[2]) * colour[3];
        }
    }
    return brightness;
}

void blur(std::vector<float>& values, std::uint32_t size, float sigma) {
    const auto radius = static_cast<int>(std::ceil(sigma * 3.0f));
    std::vector<float> kernel;
    for (int offset = -radius; offset <= radius; ++offset) {
        kernel.push_back(std::exp(-0.5f * static_cast<float>(offset * offset) / (sigma * sigma)));
    }
    std::vector<float> scratch(values.size(), 0.0f);
    const auto side = static_cast<int>(size);
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                float sum = 0.0f;
                float weight = 0.0f;
                for (int offset = -radius; offset <= radius; ++offset) {
                    const int sx = pass == 0 ? std::clamp(x + offset, 0, side - 1) : x;
                    const int sy = pass == 0 ? y : std::clamp(y + offset, 0, side - 1);
                    const float k = kernel[static_cast<std::size_t>(offset + radius)];
                    sum += values[static_cast<std::size_t>(sy * side + sx)] * k;
                    weight += k;
                }
                scratch[static_cast<std::size_t>(y * side + x)] = sum / weight;
            }
        }
        values.swap(scratch);
    }
}

float weaveHeight(float u, float v) {
    const float warpProfile = std::cos(std::numbers::pi_v<float> * (u - std::floor(u) - 0.5f));
    const float weftProfile = std::cos(std::numbers::pi_v<float> * (v - std::floor(v) - 0.5f));
    const float warpRise = 0.5f + 0.5f * std::cos(std::numbers::pi_v<float> * (v - 0.5f + std::floor(u)));
    const float weftRise = 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * (u - 0.5f + std::floor(v)));
    return std::max(warpProfile * warpRise, weftProfile * weftRise);
}

}  // namespace

RgbaImage strandFlow(const RgbaImage& texture, std::uint32_t size) {
    if (size == 0 || texture.m_width == 0 || texture.m_height == 0) {
        return RgbaImage{};
    }
    const std::vector<float> brightness = weightedBrightness(texture, size);
    const std::size_t count = brightness.size();
    std::vector<float> xx(count, 0.0f);
    std::vector<float> yy(count, 0.0f);
    std::vector<float> xy(count, 0.0f);
    const auto side = static_cast<int>(size);
    const auto at = [&](int x, int y) {
        return brightness[static_cast<std::size_t>(std::clamp(y, 0, side - 1) * side + std::clamp(x, 0, side - 1))];
    };
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const float right = at(x + 1, y - 1) + 2.0f * at(x + 1, y) + at(x + 1, y + 1);
            const float left = at(x - 1, y - 1) + 2.0f * at(x - 1, y) + at(x - 1, y + 1);
            const float below = at(x - 1, y + 1) + 2.0f * at(x, y + 1) + at(x + 1, y + 1);
            const float above = at(x - 1, y - 1) + 2.0f * at(x, y - 1) + at(x + 1, y - 1);
            const float gradientX = right - left;
            const float gradientUp = above - below;
            const auto index = static_cast<std::size_t>(y * side + x);
            xx[index] = gradientX * gradientX;
            yy[index] = gradientUp * gradientUp;
            xy[index] = gradientX * gradientUp;
        }
    }
    const float sigma = std::max(1.0f, static_cast<float>(size) * FLOW_BLUR_SHARE);
    blur(xx, size, sigma);
    blur(yy, size, sigma);
    blur(xy, size, sigma);
    RgbaImage flow = makeImage(size, size, Colour{0.5f, 1.0f, 0.5f, 1.0f});
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) * size + x;
            const float spread = xx[index] - yy[index];
            if (std::abs(spread) + std::abs(xy[index]) < SMALLEST_STRUCTURE) {
                continue;
            }
            const float across = 0.5f * std::atan2(2.0f * xy[index], spread);
            float directionX = -std::sin(across);
            float directionUp = std::cos(across);
            if (directionUp < 0.0f) {
                directionX = -directionX;
                directionUp = -directionUp;
            }
            setPixel(flow, x, y, Colour{0.5f + 0.5f * directionX, 0.5f + 0.5f * directionUp, 0.5f, 1.0f});
        }
    }
    return flow;
}

RgbaImage weaveNormalTile(std::uint32_t size, std::uint32_t threads, float depth) {
    RgbaImage tile = makeImage(size, size, FLAT_NORMAL);
    if (size == 0 || threads < WEAVE_PERIOD) {
        return tile;
    }
    const std::uint32_t evenThreads = threads + threads % WEAVE_PERIOD;
    const float threadsPerPixel = static_cast<float>(evenThreads) / static_cast<float>(size);
    const auto height = [&](float x, float y) { return weaveHeight(x * threadsPerPixel, y * threadsPerPixel) * depth; };
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float py = static_cast<float>(y) + 0.5f;
            const float slopeX = (height(px + 0.5f, py) - height(px - 0.5f, py)) / threadsPerPixel;
            const float slopeUp = (height(px, py - 0.5f) - height(px, py + 0.5f)) / threadsPerPixel;
            const float length = std::sqrt(slopeX * slopeX + slopeUp * slopeUp + 1.0f);
            setPixel(
                tile,
                x,
                y,
                Colour{0.5f - 0.5f * slopeX / length, 0.5f - 0.5f * slopeUp / length, 0.5f + 0.5f / length, 1.0f});
        }
    }
    return tile;
}

}  // namespace MakersDozen::Tools::Surface
