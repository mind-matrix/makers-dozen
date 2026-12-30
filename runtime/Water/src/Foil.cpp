#include "MakersDozen/Water/Foil.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Water {

using Junk::Core::Vec3;

namespace {

/// The coefficients of a flat plate that the flow no longer follows: its lift at half a right angle and its drag when
/// it stands across the flow.
constexpr float PLATE_LIFT = 1.05f;
constexpr float PLATE_DRAG = 1.80f;
/// How far beyond its stall a foil has become a plate, in radians.
constexpr float STALLING = 0.25f;
constexpr float SLOWEST = 1.0e-3f;

}  // namespace

Vec3 foilForce(const Foil& foil, const Vec3& flow, const Vec3& along, const Vec3& across, float density) noexcept {
    const float forwards = -dot(flow, along);
    const float sideways = dot(flow, across);
    const float speed = std::hypot(forwards, sideways);
    if (speed < SLOWEST) {
        return {};
    }
    const float angle = std::atan2(std::abs(sideways), std::abs(forwards));
    const float stalled = std::clamp((angle - foil.m_stall) / STALLING, 0.0f, 1.0f);
    const float sine = std::sin(angle);
    const float lift = std::lerp(foil.m_slope * angle, PLATE_LIFT * std::sin(2.0f * angle), stalled);
    const float drag = foil.m_drag + PLATE_DRAG * sine * sine;
    const float pressure = 0.5f * density * foil.m_area * speed;
    const Vec3 downstream = across * sideways - along * forwards;
    const Vec3 square = along * std::abs(sideways) * std::copysign(1.0f, forwards) +
                        across * std::abs(forwards) * std::copysign(1.0f, sideways);
    return (downstream * drag + square * lift) * pressure;
}

}  // namespace MakersDozen::Water
