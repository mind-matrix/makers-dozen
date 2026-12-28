#include "MakersDozen/Vehicles/VehicleDamage.h"

#include <algorithm>
#include <cstddef>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// The speed, in metres a second, up to which a blow leaves no mark.
constexpr float HARMLESS_SPEED = 1.8f;
/// How deep each metre a second above that crushes the body, in metres. Crash tests against a wall crush the front of
/// a car by about 0.6 m at 56 km/h.
constexpr float DEPTH_PER_SPEED = 0.042f;
constexpr float DEEPEST_BLOW = 0.6f;
/// How much wider the dent is than what hits, for each metre a second.
constexpr float WIDTH_PER_SPEED = 0.012f;
/// How deep a blow at the middle of a part tears it off at once, in metres.
constexpr float TEARING_DEPTH = 0.42f;
/// How far from a blow parts still suffer from it.
constexpr float PART_REACH = 0.95f;
/// How damaged a part that opens is when it no longer shuts, and how far it then stands open.
constexpr float GAPES_FROM = 0.45f;
constexpr float WIDEST_GAPE = 0.35f;

/// About where the middle of the part `part` is.
Vec3 middleOf(const VehicleFrame& frame, const RigPart& rig, Part part) {
    const Vec3& pivot = rig.m_pivot;
    const float doorHalf = 0.55f;
    switch (part) {
        case Part::BONNET:
            return {0.0f, pivot.y, 0.5f * (pivot.z + frame.m_nose)};
        case Part::BOOT:
        case Part::BOOT_RIGHT:
            return {0.5f * pivot.x, pivot.y, 0.5f * (pivot.z + frame.m_tail)};
        case Part::DOOR_FRONT_LEFT:
        case Part::DOOR_FRONT_RIGHT:
        case Part::DOOR_REAR_LEFT:
        case Part::DOOR_REAR_RIGHT:
            return pivot + Vec3{0.0f, 0.0f, -doorHalf};
        case Part::BODY:
        case Part::BUMPER_FRONT:
        case Part::BUMPER_REAR:
        case Part::STEERING_WHEEL:
        case Part::MIRROR_LEFT:
        case Part::MIRROR_RIGHT:
        case Part::COUNT:
            break;
    }
    return pivot;
}

}  // namespace

VehicleDamage::VehicleDamage(const VehicleFrame& frame, const VehicleRig& rig) : m_rig(rig), m_dents(frame) {
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        m_middles[part] = middleOf(frame, rig.m_parts[part], static_cast<Part>(part));
    }
}

std::uint32_t VehicleDamage::hit(const Blow& blow) {
    const float speed = length(blow.m_velocity);
    if (speed <= HARMLESS_SPEED) {
        return 0;
    }
    const float depth = std::min((speed - HARMLESS_SPEED) * DEPTH_PER_SPEED, DEEPEST_BLOW);
    m_dents.push(blow.m_point, blow.m_velocity * (depth / speed), blow.m_radius + speed * WIDTH_PER_SPEED);
    std::uint32_t torn = 0;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const RigPart& rig = m_rig.m_parts[part];
        const float away = length(m_middles[part] - blow.m_point);
        const float reach = PART_REACH + 0.5f * blow.m_radius;
        const bool isCarrierTorn = (torn >> static_cast<std::uint32_t>(rig.m_carrier) & 1U) != 0;
        if (!rig.m_isThere || m_damage[part] >= 1.0f || (away >= reach && !isCarrierTorn)) {
            continue;
        }
        const float harm = isCarrierTorn ? 1.0f : (1.0f - away / reach) * depth / TEARING_DEPTH;
        m_damage[part] = std::min(m_damage[part] + harm, 1.0f);
        if (rig.m_comesOff && m_damage[part] >= 1.0f) {
            torn |= 1U << part;
        }
    }
    return torn;
}

void VehicleDamage::tearOff(Part part) noexcept {
    m_damage[static_cast<std::size_t>(part)] = 1.0f;
}

void VehicleDamage::repair() {
    m_dents.repair();
    m_damage.fill(0.0f);
}

const DentField& VehicleDamage::dents() const noexcept {
    return m_dents;
}

float VehicleDamage::damageOf(Part part) const noexcept {
    return m_damage[static_cast<std::size_t>(part)];
}

float VehicleDamage::gapeOf(Part part) const noexcept {
    const float over = (damageOf(part) - GAPES_FROM) / (1.0f - GAPES_FROM);
    return m_rig[part].m_widest > 0.0f && part != Part::STEERING_WHEEL ? WIDEST_GAPE * std::max(over, 0.0f) : 0.0f;
}

}  // namespace MakersDozen::Vehicles
