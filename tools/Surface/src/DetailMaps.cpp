#include "MakersDozen/Tools/Surface/DetailMaps.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr Colour FLAT_NORMAL{0.5f, 0.5f, 1.0f, 1.0f};
constexpr std::uint32_t WEAVE_PERIOD = 2;

float weaveHeight(float u, float v) {
    const float warpProfile = std::cos(std::numbers::pi_v<float> * (u - std::floor(u) - 0.5f));
    const float weftProfile = std::cos(std::numbers::pi_v<float> * (v - std::floor(v) - 0.5f));
    const float warpRise = 0.5f + 0.5f * std::cos(std::numbers::pi_v<float> * (v - 0.5f + std::floor(u)));
    const float weftRise = 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * (u - 0.5f + std::floor(v)));
    return std::max(warpProfile * warpRise, weftProfile * weftRise);
}

}  // namespace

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
