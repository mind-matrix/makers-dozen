#include "Rudders.h"

#include <algorithm>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Driving {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How much it is kept from turning on, against its agility: a little less than it takes not to overshoot.
constexpr float STEADIES = 1.8f;

}  // namespace

Rudders::Rudders(const Vec3& inertia, float agility) noexcept : m_inertia(inertia), m_agility(agility) {
}

void Rudders::turn(
    Junk::Physics::PhysicsWorld& world,
    Junk::Physics::BodyId body,
    const Water::BodyMotion& motion,
    const Attitude& wanted,
    float share) {
    const Vec3 left = cross(wanted.m_up, wanted.m_ahead);
    const Vec3 off = (cross(motion.along(LEFT), left) + cross(motion.along(UP), wanted.m_up) +
                      cross(motion.along(AHEAD), wanted.m_ahead)) *
                     0.5f;
    const float square = m_agility * m_agility;
    Vec3 pull = off * square - (motion.m_spin - wanted.m_spin) * (STEADIES * m_agility);
    const float size = length(pull);
    if (size > square) {
        pull = pull * (square / size);
    }
    const Quat toBody = conjugate(motion.m_place.rotation);
    world.addTorque(body, motion.along(rotate(toBody, pull) * m_inertia) * share);
    const Vec3 shown = rotate(toBody, off) * m_agility;
    m_ailerons = std::clamp(-shown.z, -1.0f, 1.0f);
    m_elevators = std::clamp(-shown.x, -1.0f, 1.0f);
}

void Rudders::level(
    Junk::Physics::PhysicsWorld& world,
    Junk::Physics::BodyId body,
    const Water::BodyMotion& motion,
    float share) const {
    const Vec3 nose = motion.along(AHEAD);
    const float off = dot(cross(motion.along(UP), UP), nose);
    const float pull = m_agility * m_agility * off - STEADIES * m_agility * dot(motion.m_spin, nose);
    world.addTorque(body, nose * (share * m_inertia.z * pull));
}

void Rudders::rest(float elevators) noexcept {
    m_ailerons = 0.0f;
    m_elevators = elevators;
}

float Rudders::ailerons() const noexcept {
    return m_ailerons;
}

float Rudders::elevators() const noexcept {
    return m_elevators;
}

const Vec3& Rudders::inertia() const noexcept {
    return m_inertia;
}

}  // namespace MakersDozen::Driving
