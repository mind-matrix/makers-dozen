#include "MakersDozen/Creator/FabricWeave.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <vector>

#include "Easing.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::uint32_t SIDE = 256;
constexpr std::size_t CHANNELS = 4;
/// How much of the weave is left in each mip level.
constexpr std::array<float, 4> CONTRASTS{1.0f, 0.75f, 0.35f, 0.08f};
constexpr float PI = std::numbers::pi_v<float>;
/// How many times smoother the glossiest cloth is, as a power of two, and what limits it.
constexpr float SHINE_REACH = 1.0f;
constexpr float LEAST_ROUGHNESS = 0.22f;
constexpr float GLOSSY_REFLECTANCE = 0.06f;

constexpr std::array<FabricLook, static_cast<std::size_t>(Fabric::COUNT)> LOOKS{{
    {.m_roughness = 0.86f, .m_fibres = 0.30f, .m_depth = 0.55f, .m_tileMetres = 0.016f},
    {.m_roughness = 0.82f, .m_fibres = 0.18f, .m_depth = 0.80f, .m_tileMetres = 0.020f, .m_feel = {0.19f, 0.95f}},
    {.m_roughness = 0.88f,
     .m_fibres = 0.14f,
     .m_depth = 0.80f,
     .m_tileMetres = 0.022f,
     .m_fading = 0.45f,
     .m_feel = {0.42f, 0.65f}},
    {.m_roughness = 0.90f, .m_fibres = 0.42f, .m_depth = 0.70f, .m_tileMetres = 0.030f, .m_feel = {0.36f, 0.75f}},
    {.m_roughness = 0.92f, .m_fibres = 0.40f, .m_depth = 1.00f, .m_tileMetres = 0.056f, .m_feel = {0.38f, 0.85f}},
    {.m_roughness = 0.52f,
     .m_fibres = 0.34f,
     .m_reflectance = 0.050f,
     .m_depth = 0.25f,
     .m_tileMetres = 0.010f,
     .m_feel = {0.08f, 1.30f}},
    {.m_roughness = 0.46f,
     .m_fibres = 0.02f,
     .m_reflectance = 0.045f,
     .m_depth = 0.70f,
     .m_tileMetres = 0.036f,
     .m_feel = {0.80f, 0.35f}},
    {.m_roughness = 0.95f, .m_fibres = 0.50f, .m_depth = 0.80f, .m_tileMetres = 0.040f, .m_feel = {0.30f, 0.65f}},
    {.m_roughness = 0.66f, .m_fibres = 0.08f, .m_depth = 0.45f, .m_tileMetres = 0.020f, .m_feel = {0.11f, 0.95f}},
}};

/// A point of cloth: how high it is, over the width of a thread, and how much of it is dyed.
struct Stitch {
    float m_height = 0.0f;
    float m_dyed = 1.0f;
};

std::uint32_t wrapped(float cell, std::uint32_t cells) {
    const auto count = static_cast<float>(cells);
    return static_cast<std::uint32_t>(cell - std::floor(cell / count) * count) % cells;
}

/// Noise with `cells` cells along a tile, from 0 to 1, that repeats with it.
float smoothNoise(float x, float y, std::uint32_t cells, std::uint32_t stream) {
    const float column = std::floor(x * static_cast<float>(cells));
    const float row = std::floor(y * static_cast<float>(cells));
    const float across = smoothstep(0.0f, 1.0f, x * static_cast<float>(cells) - column);
    const float along = smoothstep(0.0f, 1.0f, y * static_cast<float>(cells) - row);
    const auto corner = [&](float right, float down) {
        return scatter(wrapped(row + down, cells) * cells + wrapped(column + right, cells), stream);
    };
    const float above = corner(0.0f, 0.0f) + (corner(1.0f, 0.0f) - corner(0.0f, 0.0f)) * across;
    const float below = corner(0.0f, 1.0f) + (corner(1.0f, 1.0f) - corner(0.0f, 1.0f)) * across;
    return above + (below - above) * along;
}

float layeredNoise(float x, float y, std::uint32_t cells, std::uint32_t stream) {
    return 0.55f * smoothNoise(x, y, cells, stream) + 0.30f * smoothNoise(x, y, cells * 2, stream + 1) +
           0.15f * smoothNoise(x, y, cells * 4, stream + 2);
}

/// Threads that cross each other: `threads` of them along a tile, each going over `over` others and then under
/// `under`, one further on with each row. `uneven` is how much their width differs, from 0 to 1.
Stitch woven(float x, float y, std::uint32_t threads, std::uint32_t over, std::uint32_t under, float uneven) {
    const auto count = static_cast<float>(threads);
    const float column = std::floor(x * count);
    const float row = std::floor(y * count);
    const float across = x * count - column - 0.5f;
    const float along = y * count - row - 0.5f;
    const std::uint32_t warp = wrapped(column, threads);
    const std::uint32_t weft = wrapped(row, threads);
    const bool isWarp = (warp + weft) % (over + under) < over;
    const float width = 1.0f - uneven * scatter(isWarp ? warp : weft, isWarp ? 11u : 12u);
    const float fromMiddle = std::abs(isWarp ? across : along) * 2.0f / width;
    const float round = std::sqrt(std::max(1.0f - fromMiddle * fromMiddle, 0.0f)) * width;
    const float dips = std::cos((isWarp ? along : across) * PI) * 0.35f;
    return {.m_height = round * (0.65f + dips), .m_dyed = isWarp ? 1.0f : 0.0f};
}

/// Columns of loops, each like a stack of Vs, as the right side of knitted cloth shows them.
Stitch knitted(float x, float y, std::uint32_t columns, std::uint32_t rows) {
    const float across = x * static_cast<float>(columns);
    const float column = std::floor(across);
    const float fromMiddle = (across - column - 0.5f) * 2.0f;
    const float side = std::abs(fromMiddle);
    const float down = y * static_cast<float>(rows) + side * 0.75f;
    const float loop = down - std::floor(down) - 0.5f;
    const float leg = std::max(1.0f - (side - 0.5f) * (side - 0.5f) * 4.6f, 0.0f);
    const float round = std::max(1.0f - loop * loop * 3.6f, 0.0f);
    const float fibres = std::sin((down * 3.0f + side * 1.5f) * 2.0f * PI) * 0.06f;
    return {.m_height = std::sqrt(leg * round) + fibres * leg};
}

/// The grain of leather: rounded cells of different sizes with creases between them.
Stitch grained(float x, float y, std::uint32_t cells) {
    const auto count = static_cast<float>(cells);
    const float column = std::floor(x * count);
    const float row = std::floor(y * count);
    float nearest = 4.0f;
    float second = 4.0f;
    for (float down = -1.0f; down <= 1.0f; ++down) {
        for (float right = -1.0f; right <= 1.0f; ++right) {
            const std::uint32_t cell = wrapped(row + down, cells) * cells + wrapped(column + right, cells);
            const float toX = column + right + 0.15f + 0.7f * scatter(cell, 21u) - x * count;
            const float toY = row + down + 0.15f + 0.7f * scatter(cell, 22u) - y * count;
            const float distance = std::sqrt(toX * toX + toY * toY);
            second = std::min(second, std::max(distance, nearest));
            nearest = std::min(nearest, distance);
        }
    }
    return {.m_height = smoothstep(0.0f, 0.35f, second - nearest) * 0.8f + layeredNoise(x, y, cells / 2, 23u) * 0.3f};
}

Stitch stitchOf(Fabric fabric, float x, float y) {
    switch (fabric) {
        case Fabric::COTTON:
        case Fabric::COUNT:
            return woven(x, y, 32, 1, 1, 0.12f);
        case Fabric::LINEN: {
            Stitch stitch = woven(x, y, 28, 1, 1, 0.45f);
            stitch.m_height *= 0.75f + 0.5f * smoothNoise(x, y, 14, 31u);
            return stitch;
        }
        case Fabric::DENIM:
            return woven(x, y, 32, 3, 1, 0.15f);
        case Fabric::WOOL: {
            Stitch stitch = woven(x, y, 24, 2, 2, 0.2f);
            stitch.m_height = stitch.m_height * 0.6f + layeredNoise(x, y, 32, 41u) * 0.5f;
            return stitch;
        }
        case Fabric::KNIT:
            return knitted(x, y, 14, 18);
        case Fabric::SILK:
            return woven(x, y, 40, 7, 1, 0.1f);
        case Fabric::LEATHER:
            return grained(x, y, 24);
        case Fabric::FLEECE:
            return {.m_height = layeredNoise(x, y, 16, 51u) * 1.6f};
        case Fabric::TECHNICAL: {
            Stitch stitch = woven(x, y, 40, 1, 1, 0.05f);
            const float column = x * 4.0f - std::floor(x * 4.0f);
            const float row = y * 4.0f - std::floor(y * 4.0f);
            stitch.m_height = stitch.m_height * 0.6f + (std::min(column, row) < 0.06f ? 0.7f : 0.0f);
            return stitch;
        }
    }
    return {};
}

std::uint8_t byteOf(float share) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(share, 0.0f, 1.0f) * 255.0f));
}

}  // namespace

const FabricLook& fabricLook(Fabric fabric) noexcept {
    return LOOKS[std::min(static_cast<std::size_t>(fabric), LOOKS.size() - 1)];
}

FabricLook fabricLook(const GarmentDesign& design) noexcept {
    FabricLook look = fabricLook(design.m_fabric);
    const float shine = std::clamp(design.m_shine, -1.0f, 1.0f);
    const float gloss = std::max(shine, 0.0f);
    look.m_roughness = std::clamp(look.m_roughness * std::exp2(-SHINE_REACH * shine), LEAST_ROUGHNESS, 1.0f);
    look.m_reflectance += (GLOSSY_REFLECTANCE - look.m_reflectance) * gloss;
    look.m_fibres *= 1.0f - gloss;
    return look;
}

ColourImage weaveTile(Fabric fabric) {
    std::vector<Stitch> stitches(static_cast<std::size_t>(SIDE) * SIDE);
    for (std::uint32_t y = 0; y < SIDE; ++y) {
        for (std::uint32_t x = 0; x < SIDE; ++x) {
            stitches[static_cast<std::size_t>(y) * SIDE + x] =
                stitchOf(fabric, (static_cast<float>(x) + 0.5f) / SIDE, (static_cast<float>(y) + 0.5f) / SIDE);
        }
    }
    const auto heightAt = [&](std::uint32_t x, std::uint32_t y) {
        return stitches[static_cast<std::size_t>(y % SIDE) * SIDE + x % SIDE].m_height;
    };
    ColourImage tile{.m_width = SIDE, .m_height = SIDE, .m_texels = {}};
    tile.m_texels.resize(stitches.size() * CHANNELS);
    for (std::uint32_t y = 0; y < SIDE; ++y) {
        for (std::uint32_t x = 0; x < SIDE; ++x) {
            const std::size_t at = static_cast<std::size_t>(y) * SIDE + x;
            const float right = heightAt(x + SIDE - 1, y) - heightAt(x + 1, y);
            const float up = heightAt(x, y + 1) - heightAt(x, y + SIDE - 1);
            tile.m_texels[at * CHANNELS] = byteOf(0.5f + 0.5f * right);
            tile.m_texels[at * CHANNELS + 1] = byteOf(0.5f + 0.5f * up);
            tile.m_texels[at * CHANNELS + 2] = byteOf(0.55f + 0.45f * stitches[at].m_height);
            tile.m_texels[at * CHANNELS + 3] = byteOf(stitches[at].m_dyed);
        }
    }
    return tile;
}

std::vector<ColourImage> weaveLevels(Fabric fabric) {
    std::vector<ColourImage> levels{weaveTile(fabric)};
    std::ranges::move(mipLevels(levels.front(), false), std::back_inserter(levels));
    const std::vector<std::uint8_t> mean = levels.back().m_texels;
    for (std::size_t level = 0; level < levels.size(); ++level) {
        const float contrast = level < CONTRASTS.size() ? CONTRASTS[level] : 0.0f;
        for (std::size_t at = 0; at < levels[level].m_texels.size(); ++at) {
            std::uint8_t& texel = levels[level].m_texels[at];
            const auto middle = static_cast<float>(mean[at % CHANNELS]);
            texel = static_cast<std::uint8_t>(std::lround(middle + (static_cast<float>(texel) - middle) * contrast));
        }
    }
    return levels;
}

}  // namespace MakersDozen::Creator
