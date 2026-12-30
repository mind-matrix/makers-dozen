#include "RippleTexture.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Water {
namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr std::size_t WAVES = 36;
/// The turn between waves that follow each other, which spreads them evenly, and how often the longest and the
/// shortest repeat on the square.
constexpr float GOLDEN_TURN = 2.39996f;
constexpr float LONGEST = 3.0f;
constexpr float SHORTEST = 17.0f;
/// How much of the slope of the steepest places fits in a texel, and of the height.
constexpr float SLOPE_SCALE = 0.42f;
constexpr float HEIGHT_SCALE = 0.40f;

std::uint8_t signedTexel(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(0.5f + 0.5f * value, 0.0f, 1.0f) * 255.0f));
}

float fraction(float value) {
    return value - std::floor(value);
}

/// How close `x` and `y`, from 0 to 1, are to the edge between irregular bubbles, `cells` along each side.
float bubbleEdge(float x, float y, int cells) {
    float nearest = 8.0f;
    float second = 8.0f;
    const auto column = static_cast<int>(x * static_cast<float>(cells));
    const auto row = static_cast<int>(y * static_cast<float>(cells));
    for (int index = 0; index < 9; ++index) {
        const int atX = column + index % 3 - 1;
        const int atY = row + index / 3 - 1;
        const auto seed = static_cast<float>((atX + cells) % cells * 57 + (atY + cells) % cells * 113 + 7);
        const float middleX = static_cast<float>(atX) + fraction(std::sin(seed * 12.9898f) * 43758.5f);
        const float middleY = static_cast<float>(atY) + fraction(std::sin(seed * 78.2330f) * 24634.6f);
        const float away = std::hypot(x * static_cast<float>(cells) - middleX, y * static_cast<float>(cells) - middleY);
        if (away < nearest) {
            second = nearest;
            nearest = away;
        } else {
            second = std::min(second, away);
        }
    }
    return second - nearest;
}

RippleTexture::Texel texelAt(float x, float y) {
    float slopeX = 0.0f;
    float slopeY = 0.0f;
    float height = 0.0f;
    for (std::size_t wave = 0; wave < WAVES; ++wave) {
        const auto number = static_cast<float>(wave);
        const float share = number / static_cast<float>(WAVES - 1);
        const float often = std::lerp(LONGEST, SHORTEST, share);
        const float alongX = std::round(often * std::cos(number * GOLDEN_TURN));
        const float alongY = std::round(often * std::sin(number * GOLDEN_TURN));
        const float phase = TURN * (alongX * x + alongY * y) + number * number * 1.7f;
        const float size = std::hypot(alongX, alongY);
        const float strength = 1.0f / std::sqrt(static_cast<float>(WAVES));
        slopeX += alongX / size * strength * std::cos(phase);
        slopeY += alongY / size * strength * std::cos(phase);
        height += strength * std::sin(phase) * LONGEST / size;
    }
    const float foam = 0.55f * std::min(bubbleEdge(x, y, 7), 1.0f) + 0.45f * std::min(bubbleEdge(x, y, 19), 1.0f);
    return {
        signedTexel(slopeX * SLOPE_SCALE),
        signedTexel(slopeY * SLOPE_SCALE),
        signedTexel(height * HEIGHT_SCALE),
        static_cast<std::uint8_t>(std::lround(std::clamp(foam, 0.0f, 1.0f) * 255.0f))};
}

}  // namespace

RippleTexture::RippleTexture() {
    std::vector<Texel>& finest = m_levels[0];
    finest.reserve(SIDE * SIDE);
    for (std::size_t row = 0; row < SIDE; ++row) {
        for (std::size_t column = 0; column < SIDE; ++column) {
            finest.push_back(texelAt(static_cast<float>(column) / SIDE, static_cast<float>(row) / SIDE));
        }
    }
    for (std::size_t level = 1; level < LEVELS; ++level) {
        const std::size_t side = SIDE >> level;
        const std::vector<Texel>& finer = m_levels[level - 1];
        for (std::size_t index = 0; index < side * side; ++index) {
            const std::size_t corner = index / side * 2 * (2 * side) + index % side * 2;
            Texel& texel = m_levels[level].emplace_back();
            for (std::size_t part = 0; part < texel.size(); ++part) {
                const unsigned sum = 0U + finer[corner][part] + finer[corner + 1][part] +
                                     finer[corner + 2 * side][part] + finer[corner + 2 * side + 1][part];
                texel[part] = static_cast<std::uint8_t>((sum + 2U) / 4U);
            }
        }
    }
}

const std::vector<RippleTexture::Texel>& RippleTexture::level(std::size_t level) const noexcept {
    return m_levels[level];
}

}  // namespace MakersDozen::Water
