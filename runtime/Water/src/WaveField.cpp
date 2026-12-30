#include "MakersDozen/Water/WaveField.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Water {

using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float GRAVITY = 9.81f;

/// A train of waves against the longest one: its length, its share of the height, how far it is turned from the way of
/// the wind in radians, and where it starts.
struct Kind {
    float m_length = 1.0f;
    float m_share = 1.0f;
    float m_turn = 0.0f;
    float m_start = 0.0f;
};

constexpr std::array<Kind, WaveField::TRAINS> KINDS{{
    {1.00f, 0.34f, 0.10f, 0.3f},
    {0.71f, 0.24f, -0.38f, 2.1f},
    {0.52f, 0.16f, 0.62f, 4.4f},
    {0.37f, 0.12f, -0.15f, 1.2f},
    {0.26f, 0.08f, 0.95f, 5.3f},
    {0.19f, 0.06f, -0.80f, 3.6f},
}};

/// How long the longest waves are when there are hardly any, and how much longer they are for each metre of height.
constexpr float SHORTEST = 5.0f;
constexpr float LENGTHENING = 16.0f;

}  // namespace

WaveField::WaveField(float height, const Vec3& towards) : m_height(std::max(height, 0.0f)) {
    const float heading = std::atan2(towards.x, towards.z);
    const float longest = SHORTEST + LENGTHENING * m_height;
    for (std::size_t index = 0; index < TRAINS; ++index) {
        const Kind& kind = KINDS[index];
        const float number = TURN / (kind.m_length * longest);
        m_trains[index] = {
            .m_alongX = number * std::sin(heading + kind.m_turn),
            .m_alongZ = number * std::cos(heading + kind.m_turn),
            .m_rate = std::sqrt(GRAVITY * number),
            .m_halfHeight = 0.5f * m_height * kind.m_share,
            .m_start = kind.m_start};
    }
}

WavePoint WaveField::at(float x, float z, float seconds) const noexcept {
    WavePoint point;
    float slopeX = 0.0f;
    float slopeZ = 0.0f;
    for (const Train& train : m_trains) {
        const float still = std::fmod(train.m_start - train.m_rate * seconds, TURN);
        const float phase = train.m_alongX * x + train.m_alongZ * z + still;
        const float swing = train.m_halfHeight * std::cos(phase);
        point.m_height += train.m_halfHeight * std::sin(phase);
        point.m_rise -= train.m_rate * swing;
        slopeX += train.m_alongX * swing;
        slopeZ += train.m_alongZ * swing;
    }
    point.m_normal = normalize(Vec3{-slopeX, 1.0f, -slopeZ});
    return point;
}

std::array<Vec4, WaveField::TRAINS> WaveField::trains(float seconds) const noexcept {
    std::array<Vec4, TRAINS> trains{};
    std::ranges::transform(m_trains, trains.begin(), [seconds](const Train& train) {
        const float still = std::fmod(train.m_start - train.m_rate * seconds, TURN);
        return Vec4{train.m_alongX, train.m_alongZ, train.m_halfHeight, still};
    });
    return trains;
}

float WaveField::height() const noexcept {
    return m_height;
}

}  // namespace MakersDozen::Water
