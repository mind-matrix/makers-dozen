#include "WrappedPoint.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float QUARTER_TURN = 0.5f * std::numbers::pi_v<float>;
constexpr float STEP = 0.004f;

}  // namespace

CornerPoint cornerAt(float share, float squareness) noexcept {
    const float angle = QUARTER_TURN * share;
    const float across = std::sin(angle);
    const float along = std::cos(angle);
    const float size =
        std::pow(std::pow(std::abs(across), squareness) + std::pow(std::abs(along), squareness), 1.0f / squareness);
    return {across / size, along / size};
}

float shareAlong(float along, float squareness) noexcept {
    const float across = std::pow(1.0f - std::pow(along, squareness), 1.0f / squareness);
    return std::atan2(across, along) / QUARTER_TURN;
}

SheetPoint surfacePoint(
    const std::function<Vec3(float, float)>& surface,
    float u,
    float v,
    Stretch across,
    Stretch down,
    const Vec3& outwards) {
    const auto inside = [](float value, Stretch stretch) { return std::clamp(value, stretch.m_first, stretch.m_last); };
    const Vec3 alongU = surface(inside(u + STEP, across), v) - surface(inside(u - STEP, across), v);
    const Vec3 alongV = surface(u, inside(v + STEP, down)) - surface(u, inside(v - STEP, down));
    const Vec3 normal = normalize(cross(normalize(alongU), normalize(alongV)));
    return {surface(u, v), dot(normal, outwards) < 0.0f ? -normal : normal};
}

}  // namespace MakersDozen::Vehicles
