#include "Wings.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Driving {

using Junk::Core::Vec3;

namespace {

constexpr float PI = std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// The lift of a wing that lies along the flow against its most with the flaps in, and what they add against all.
constexpr float LEVEL_LIFT = 0.16f;
constexpr float FLAPS_ADD = 0.36f;
/// How well a wing of its shape spreads its lift, how much a stalled one holds back that lies across the flow, and how
/// much the fuselage does that is blown at from the side.
constexpr float SPREAD = 0.80f;
constexpr float BROADSIDE = 1.1f;
constexpr float SIDE_FORCE = 0.35f;
/// How much of its lift a wing loses for each bit that it would have beyond the most.
constexpr float STALLS = 0.5f;
/// The speed in metres a second below which the air does nothing.
constexpr float STILL_AIR = 0.5f;

}  // namespace

Wings::Wings(const Vehicles::AircraftMeasures& aircraft, float mostLift) :
        m_area(aircraft.m_wingArea), m_aside(aircraft.m_wing.x) {
    if (m_area <= 0.0f) {
        return;
    }
    const float slenderness = 4.0f * aircraft.m_halfSpan * aircraft.m_halfSpan / m_area;
    m_slope = 2.0f * PI / (1.0f + 2.0f / slenderness);
    m_flaps = FLAPS_ADD * mostLift;
    m_most = mostLift - m_flaps;
    m_induced = 1.0f / (PI * slenderness * SPREAD);
}

float Wings::area() const noexcept {
    return m_area;
}

float Wings::mostWith(float flaps) const noexcept {
    return m_most + m_flaps * flaps;
}

float Wings::levelWith(float flaps) const noexcept {
    return LEVEL_LIFT * m_most + m_flaps * flaps;
}

float Wings::angleFor(float coefficient, float flaps) const noexcept {
    return (coefficient - levelWith(flaps)) / m_slope;
}

void Wings::push(
    Junk::Physics::PhysicsWorld& world,
    Junk::Physics::BodyId body,
    const Water::BodyMotion& motion,
    float pressure,
    float flaps,
    const Still& still) const {
    const float speed = length(motion.m_velocity);
    if (speed < STILL_AIR) {
        return;
    }
    const Vec3 way = motion.m_velocity / speed;
    const Vec3 up = motion.along(UP);
    const Vec3 left = motion.along(LEFT);
    const float angle = std::atan2(-dot(way, up), dot(way, motion.along(AHEAD)));
    const float most = mostWith(flaps);
    const float straight = levelWith(flaps) + m_slope * angle;
    const float beyond = std::max(std::abs(straight) - most, 0.0f);
    float coefficient = straight;
    float holds = 0.0f;
    if (beyond > 0.0f) {
        const float remains = std::copysign(std::max(most - STALLS * beyond, 0.0f), straight);
        const float broad = std::sin(2.0f * angle);
        coefficient = std::abs(remains) < std::abs(broad) ? broad : remains;
        holds = BROADSIDE * std::sin(angle) * std::sin(angle);
    }
    holds += m_induced * coefficient * coefficient;
    const Vec3 across = up - way * dot(up, way);
    const Vec3 upwards = across / std::max(length(across), 1.0e-3f);
    const Vec3 force = (upwards * coefficient - way * holds) * (0.5f * pressure * m_area);
    for (const float side : {1.0f, -1.0f}) {
        if (side > 0.0f ? still.m_left : still.m_right) {
            world.addForce(body, force);
        }
    }
    if (still.m_left != still.m_right) {
        world.addTorque(body, cross(left * (still.m_left ? m_aside : -m_aside), force));
    }
    world.addForce(body, left * (-SIDE_FORCE * pressure * m_area * dot(way, left)));
}

}  // namespace MakersDozen::Driving
