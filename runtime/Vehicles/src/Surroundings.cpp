#include "Surroundings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float PI = std::numbers::pi_v<float>;

/// A bright rectangle in the distance.
struct Panel {
    Vec3 m_towards{};
    /// Half its width and height, as tangents seen from the vehicle.
    float m_halfWidth = 0.5f;
    float m_halfHeight = 0.5f;
    Vec3 m_light{};
};

const std::array<Panel, 7>& studioPanels() {
    static const std::array<Panel, 7> PANELS{{
        {normalize(Vec3{0.50f, 1.0f, 0.0f}), 0.085f, 1.70f, Vec3{12.0f, 12.2f, 12.8f}},
        {normalize(Vec3{-0.50f, 1.0f, 0.0f}), 0.085f, 1.70f, Vec3{12.0f, 12.2f, 12.8f}},
        {normalize(Vec3{1.0f, 0.36f, 0.10f}), 1.30f, 0.045f, Vec3{7.5f, 8.0f, 9.2f}},
        {normalize(Vec3{-1.0f, 0.36f, 0.10f}), 1.30f, 0.045f, Vec3{8.0f, 7.6f, 7.0f}},
        {normalize(Vec3{0.25f, 0.30f, 1.0f}), 0.70f, 0.060f, Vec3{6.0f, 6.2f, 6.6f}},
        {normalize(Vec3{-0.70f, 0.75f, 0.80f}), 0.24f, 0.18f, Vec3{9.0f, 8.6f, 8.0f}},
        {normalize(Vec3{-0.20f, 0.32f, -1.0f}), 0.70f, 0.060f, Vec3{5.4f, 5.6f, 6.4f}},
    }};
    return PANELS;
}

const std::array<Panel, 7>& nightPanels() {
    static const std::array<Panel, 7> PANELS{{
        {normalize(Vec3{0.30f, 0.90f, 0.75f}), 0.060f, 0.035f, Vec3{22.0f, 14.0f, 6.0f}},
        {normalize(Vec3{0.30f, 0.90f, -0.75f}), 0.060f, 0.035f, Vec3{22.0f, 14.0f, 6.0f}},
        {normalize(Vec3{-1.0f, 0.62f, 0.05f}), 0.050f, 0.030f, Vec3{20.0f, 13.0f, 6.0f}},
        {normalize(Vec3{1.0f, 0.13f, 0.25f}), 0.34f, 0.030f, Vec3{0.15f, 1.7f, 2.8f}},
        {normalize(Vec3{-1.0f, 0.11f, -0.40f}), 0.22f, 0.035f, Vec3{2.8f, 0.3f, 1.4f}},
        {normalize(Vec3{-0.45f, 0.14f, 1.0f}), 0.30f, 0.07f, Vec3{2.4f, 1.9f, 1.2f}},
        {normalize(Vec3{0.35f, 0.12f, -1.0f}), 0.34f, 0.06f, Vec3{1.5f, 1.7f, 2.1f}},
    }};
    return PANELS;
}

float smooth(float from, float to, float at) {
    const float share = std::clamp((at - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

Vec3 panelLight(std::span<const Panel> panels, const Vec3& direction, float softness) {
    Vec3 light;
    for (const Panel& panel : panels) {
        const float ahead = dot(direction, panel.m_towards);
        if (ahead <= 0.05f) {
            continue;
        }
        const Vec3 across = normalize(cross(Vec3{0.0f, 1.0f, 0.02f}, panel.m_towards));
        const Vec3 upwards = cross(panel.m_towards, across);
        const float x = panel.m_halfWidth - std::abs(dot(direction, across) / ahead);
        const float y = panel.m_halfHeight - std::abs(dot(direction, upwards) / ahead);
        light = light + panel.m_light * (smooth(-softness, softness, x) * smooth(-softness, softness, y));
    }
    return light;
}

float hash(int x, int y) {
    auto mixed = static_cast<std::uint32_t>(x) * 0x9E3779B1U ^ static_cast<std::uint32_t>(y) * 0x85EBCA77U;
    mixed = (mixed ^ (mixed >> 15U)) * 0xC2B2AE3DU;
    return static_cast<float>((mixed ^ (mixed >> 13U)) & 0xFFFFU) / 65535.0f;
}

/// Smooth noise of one cell per unit, from 0 to 1.
float noise(float x, float y) {
    const float column = std::floor(x);
    const float row = std::floor(y);
    const float across = smooth(0.0f, 1.0f, x - column);
    const float down = smooth(0.0f, 1.0f, y - row);
    const int left = static_cast<int>(column);
    const int top = static_cast<int>(row);
    return std::lerp(
        std::lerp(hash(left, top), hash(left + 1, top), across),
        std::lerp(hash(left, top + 1), hash(left + 1, top + 1), across),
        down);
}

float cloud(float x, float y) {
    return 0.52f * noise(x, y) + 0.28f * noise(2.1f * x + 7.0f, 2.1f * y) + 0.20f * noise(4.3f * x, 4.3f * y + 3.0f);
}

/// Heights of what stands around the place in every direction, as sines, `rows` things to a turn.
float skyline(const Vec3& direction, float rows, float height) {
    const float around = (std::atan2(direction.x, direction.z) / PI + 1.0f) * 0.5f * rows;
    const float low = 0.45f + 0.55f * noise(around, 1.0f);
    return height * (low + 0.18f * noise(around * 5.0f, 9.0f));
}

Vec3 dayLight(const Vec3& direction) {
    constexpr Vec3 GROUND{0.20f, 0.19f, 0.175f};
    constexpr Vec3 HORIZON{0.78f, 0.98f, 1.25f};
    constexpr Vec3 ZENITH{0.13f, 0.32f, 0.86f};
    constexpr Vec3 TREES{0.055f, 0.070f, 0.040f};
    constexpr Vec3 CLOUDS{1.75f, 1.75f, 1.80f};
    const float up = direction.y;
    if (up < 0.0f) {
        return lerp(GROUND * 0.85f, GROUND, smooth(-0.5f, 0.0f, up));
    }
    Vec3 sky = lerp(HORIZON, ZENITH, std::pow(std::min(up * 1.15f, 1.0f), 0.55f));
    const float reach = 1.0f / (up + 0.16f);
    const float cover = smooth(0.47f, 0.70f, cloud(direction.x * reach * 1.1f + 3.0f, direction.z * reach * 1.1f));
    sky = lerp(sky, CLOUDS, cover * smooth(0.02f, 0.22f, up) * 0.85f);
    const float edge = up - skyline(direction, 26.0f, 0.085f);
    return lerp(TREES + sky * 0.05f, sky, smooth(-0.006f, 0.006f, edge));
}

Vec3 nightLight(const Vec3& direction) {
    constexpr Vec3 SKY{0.030f, 0.040f, 0.085f};
    constexpr Vec3 GLOW{0.150f, 0.105f, 0.095f};
    constexpr Vec3 GROUND{0.010f, 0.010f, 0.012f};
    const float up = direction.y;
    Vec3 light = up < 0.0f ? GROUND : lerp(GLOW, SKY, smooth(0.0f, 0.55f, up));
    const float around = std::atan2(direction.x, direction.z) / PI * 170.0f;
    const float height = up * 105.0f;
    if (up > 0.0f && up < skyline(direction, 18.0f, 0.20f)) {
        const bool isLit = hash(static_cast<int>(std::floor(around)), static_cast<int>(std::floor(height))) > 0.80f;
        light = isLit ? Vec3{0.62f, 0.42f, 0.20f} : Vec3{0.012f, 0.012f, 0.016f};
    }
    return light + panelLight(nightPanels(), direction, 0.015f);
}

Vec3 studioLight(const Vec3& direction) {
    constexpr Vec3 FLOOR{0.030f, 0.031f, 0.034f};
    constexpr Vec3 WALL{0.115f, 0.120f, 0.132f};
    constexpr Vec3 CEILING{0.012f, 0.012f, 0.015f};
    const float up = direction.y;
    const Vec3 room =
        up < 0.0f ? lerp(WALL, FLOOR, smooth(0.0f, 0.22f, -up)) : lerp(WALL, CEILING, smooth(0.0f, 0.5f, up));
    return room + panelLight(studioPanels(), direction, 0.03f);
}

}  // namespace

Vec3 surroundingLight(Setting setting, const Vec3& direction) {
    switch (setting) {
        case Setting::DAY:
            return dayLight(direction);
        case Setting::NIGHT:
            return nightLight(direction);
        case Setting::STUDIO:
        case Setting::COUNT:
            break;
    }
    return studioLight(direction);
}

}  // namespace MakersDozen::Vehicles
