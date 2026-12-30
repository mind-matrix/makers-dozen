#include "MakersDozen/Vehicles/VehicleDamage.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// The speed, in metres a second, up to which a blow leaves no mark: bumpers take 8 km/h without any, and low-speed
/// tests at 15 km/h do little more than scratch them.
constexpr float HARMLESS_SPEED = 3.3f;
/// The same for the roof, which no bumper or beam holds, and how far below its top it counts as hit, in metres.
constexpr float HARMLESS_ROOF_SPEED = 1.2f;
constexpr float ROOF_DEPTH = 0.3f;
/// How deep each metre a second above that crushes the body, in metres. Crash tests against a wall crush the front of
/// a car by about 0.6 m at 56 km/h; two thirds of that let a vehicle drive on after a few crashes.
constexpr float DEPTH_PER_SPEED = 0.031f;
constexpr float DEEPEST_BLOW = 0.6f;
/// How much of a blow from below the frame of the vehicle lets through, how upright the blow is then, and how high
/// above the sills it still hits the frame, in metres.
constexpr float UNDERSIDE_SHARE = 0.45f;
constexpr float UPRIGHT = 0.7f;
constexpr float FRAME_HEIGHT = 0.25f;
/// How much wider the dent is than what hits, for each metre a second.
constexpr float WIDTH_PER_SPEED = 0.012f;
/// How deep a blow at the middle of a part tears it off at once, in metres.
constexpr float TEARING_DEPTH = 0.52f;
/// How far from a blow parts still suffer from it.
constexpr float PART_REACH = 0.95f;
/// How much sooner blades break that turn.
constexpr float BLADES_BREAK = 4.0f;
/// How fast a blow is, in metres a second, that shakes the wings and the tail of an aircraft loose wherever it hits,
/// and how much faster one that tears them off.
constexpr float SHAKES_FROM = 22.0f;
constexpr float SHAKES_OFF = 30.0f;
/// How damaged a part that opens is when it no longer shuts, and how far it then stands open.
constexpr float GAPES_FROM = 0.45f;
constexpr float WIDEST_GAPE = 0.35f;
/// How damaged a bumper is when it comes loose at one end, and how far it hangs down in the end, in radians.
constexpr float SAGS_FROM = 0.35f;
constexpr float DEEPEST_SAG = 0.15f;
/// How deep a crash is, in metres, before it reaches the radiator, and how much deeper one is that wrecks the engine.
constexpr float RADIATOR_DEPTH = 0.11f;
constexpr float ENGINE_DEPTH = 0.70f;
/// How far from the engine a blow harms it most, and how far at all, in metres.
constexpr float ENGINE_NEAR = 0.7f;
constexpr float ENGINE_FAR = 1.5f;
/// The same for wheels, and how much they bend for each metre that a blow is deep, in radians.
constexpr float WHEEL_NEAR = 0.35f;
constexpr float WHEEL_FAR = 0.95f;
constexpr float BEND_PER_DEPTH = 0.42f;
constexpr float WIDEST_BEND = 0.17f;
/// How long the scratches are that a blow leaves for each metre that it is deep, and the longest, in metres.
constexpr float SCUFF_PER_DEPTH = 1.6f;
constexpr float LONGEST_SCUFF = 0.40f;

/// From 1 up to `near` to 0 at `far`.
float closeness(float away, float near, float far) {
    return std::clamp((far - away) / (far - near), 0.0f, 1.0f);
}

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
        default:
            return pivot;
    }
}

/// Whether `part` is a wing or the tail of an aircraft.
bool isAirframe(BodyStyle style, Part part) {
    return isAircraft(style) && (part == Part::WING_LEFT || part == Part::WING_RIGHT || part == Part::TAIL);
}

/// How far `point` is from the edge of `plate`, on the side `side`.
float awayFrom(const PlateMeasures& plate, float side, const Vec3& point) {
    const Vec3 at = point * Vec3{side, 1.0f, 1.0f};
    const Vec3 root = (plate.m_rootFront + plate.m_rootRear) * 0.5f;
    const Vec3 way = (plate.m_tipFront + plate.m_tipRear) * 0.5f - root;
    const float along = std::clamp(dot(at - root, way) / std::max(dot(way, way), 1.0e-6f), 0.0f, 1.0f);
    const float chord =
        std::lerp(length(plate.m_rootFront - plate.m_rootRear), length(plate.m_tipFront - plate.m_tipRear), along);
    return std::max(length(at - root - way * along) - 0.5f * chord, 0.0f);
}

/// How far `point` is from the disc of the radius `radius` around `middle` that blades sweep, which faces `axis`.
float awayFromDisc(const Vec3& middle, float radius, const Vec3& axis, const Vec3& point) {
    const float off = dot(point - middle, axis);
    const float out = std::max(length(point - middle - axis * off) - radius, 0.0f);
    return std::hypot(off, out);
}

/// How far `point` is from `part`, whose middle is at `middle`: what is large on an aircraft is near all around.
float awayFrom(const VehicleFrame& frame, Part part, const Vec3& middle, const Vec3& point) {
    const AircraftMeasures& aircraft = frame.m_aircraft;
    if (!isAircraft(frame.m_style)) {
        return length(middle - point);
    }
    switch (part) {
        case Part::WING_LEFT:
            return awayFrom(aircraft.m_wingPlate, 1.0f, point);
        case Part::WING_RIGHT:
            return awayFrom(aircraft.m_wingPlate, -1.0f, point);
        case Part::TAIL:
            return std::min(
                {awayFrom(aircraft.m_finPlate, 1.0f, point),
                 awayFrom(aircraft.m_finPlate, -1.0f, point),
                 awayFrom(aircraft.m_tailPlate, 1.0f, point),
                 awayFrom(aircraft.m_tailPlate, -1.0f, point)});
        case Part::PROPELLER:
        case Part::PROPELLER_RIGHT:
            return awayFromDisc(middle, aircraft.m_propellerRadius, {0.0f, 0.0f, 1.0f}, point);
        case Part::ROTOR_BLADES:
            return awayFromDisc(middle, aircraft.m_rotorRadius, {0.0f, 1.0f, 0.0f}, point);
        case Part::TAIL_ROTOR:
            return awayFromDisc(middle, aircraft.m_tailRotorRadius, {1.0f, 0.0f, 0.0f}, point);
        default:
            return length(middle - point);
    }
}

}  // namespace

VehicleDamage::VehicleDamage(const VehicleFrame& frame, const VehicleRig& rig) :
        m_frame(frame), m_rig(rig), m_dents(frame), m_scrapes(frame) {
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        m_middles[part] = middleOf(frame, rig.m_parts[part], static_cast<Part>(part));
    }
}

PartSet VehicleDamage::hit(const Blow& blow) {
    const float speed = length(blow.m_velocity);
    const bool isFromBelow = blow.m_velocity.y > UPRIGHT * speed && blow.m_point.y < m_frame.m_sill + FRAME_HEIGHT;
    const float felt = isFromBelow ? speed * UNDERSIDE_SHARE : speed;
    const bool isOnRoof = blow.m_point.y > m_frame.m_roofHeight - ROOF_DEPTH;
    const float harmless = isOnRoof ? HARMLESS_ROOF_SPEED : HARMLESS_SPEED;
    if (felt <= harmless) {
        return 0;
    }
    const float depth = std::min((felt - harmless) * DEPTH_PER_SPEED, DEEPEST_BLOW);
    m_dents.push(
        blow.m_point, blow.m_velocity * (m_frame.m_softness * depth / speed), blow.m_radius + felt * WIDTH_PER_SPEED);
    scuff(blow, depth);
    bendWheels(blow, depth);
    const float near = closeness(length(m_frame.m_engine - blow.m_point), ENGINE_NEAR, ENGINE_FAR);
    wearEngine(near * std::max(depth - RADIATOR_DEPTH, 0.0f) / ENGINE_DEPTH);
    PartSet torn = 0;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const RigPart& rig = m_rig.m_parts[part];
        const float away = awayFrom(m_frame, static_cast<Part>(part), m_middles[part], blow.m_point);
        const float reach = PART_REACH + 0.5f * blow.m_radius;
        const bool isCarrierTorn = (torn & setOf(rig.m_carrier)) != 0;
        const float shaken =
            isAirframe(m_frame.m_style, static_cast<Part>(part)) ? (felt - SHAKES_FROM) / SHAKES_OFF : 0.0f;
        if (!rig.m_isThere || m_damage[part] >= 1.0f || (away >= reach && !isCarrierTorn && shaken <= 0.0f)) {
            continue;
        }
        const float weak =
            isAircraft(m_frame.m_style) && VehicleRig::isBladed(static_cast<Part>(part)) ? BLADES_BREAK : 1.0f;
        const float closest = std::max(1.0f - away / reach, 0.0f);
        const float harm = isCarrierTorn ? 1.0f : weak * closest * depth / TEARING_DEPTH + std::max(shaken, 0.0f);
        const float side = blow.m_point.x >= m_middles[part].x ? 1.0f : -1.0f;
        m_sides[part] = std::lerp(m_sides[part], side, harm / (m_damage[part] + harm));
        m_damage[part] = std::min(m_damage[part] + harm, 1.0f);
        if (rig.m_comesOff && m_damage[part] >= 1.0f) {
            torn |= setOf(static_cast<Part>(part));
        }
    }
    return torn;
}

void VehicleDamage::bendWheels(const Blow& blow, float depth) {
    for (std::size_t wheel = 0; wheel < 2 * m_frame.m_axleCount; ++wheel) {
        if (!m_frame.hasWheel(wheel / 2, wheel % 2 == 0)) {
            continue;
        }
        const Vec3 away = blow.m_point - m_frame.wheelMiddle(wheel / 2, wheel % 2 == 0);
        const float bend = closeness(length(away), WHEEL_NEAR, WHEEL_FAR) * depth * BEND_PER_DEPTH;
        if (bend <= 0.0f) {
            continue;
        }
        const Vec3 push = blow.m_velocity * (1.0f / length(blow.m_velocity));
        const float outwards = wheel % 2 == 0 ? 1.0f : -1.0f;
        const float turning = push.x * away.z - push.z * away.x;
        WheelBend& bent = m_bends[wheel];
        bent.m_toe = std::clamp(bent.m_toe + std::copysign(bend, turning), -WIDEST_BEND, WIDEST_BEND);
        bent.m_camber = std::clamp(bent.m_camber - outwards * bend, -WIDEST_BEND, WIDEST_BEND);
    }
}

void VehicleDamage::scuff(const Blow& blow, float depth) {
    const float speed = length(blow.m_velocity);
    const Vec3 normal = blow.m_velocity * (-1.0f / speed);
    const Vec3 across = std::abs(normal.y) > UPRIGHT ? Vec3{0.0f, 0.0f, 1.0f} : cross(Vec3{0.0f, 1.0f, 0.0f}, normal);
    const float way = std::min(depth * SCUFF_PER_DEPTH, LONGEST_SCUFF);
    m_scrapes.scrape(
        {.m_point = blow.m_point,
         .m_slide = normalize(across + Vec3{0.0f, -0.35f, 0.0f}) * way,
         .m_normal = normal,
         .m_radius = 0.7f * blow.m_radius,
         .m_force = 1.0f});
}

void VehicleDamage::scrape(const Scrape& scrape) {
    m_scrapes.scrape(scrape);
}

void VehicleDamage::wearEngine(float harm) noexcept {
    if (hasEngine(m_frame.m_style)) {
        m_engineDamage = std::clamp(m_engineDamage + harm, 0.0f, 1.0f);
    }
}

void VehicleDamage::tearOff(Part part) noexcept {
    m_damage[static_cast<std::size_t>(part)] = 1.0f;
}

void VehicleDamage::repair() {
    m_dents.repair();
    m_scrapes.repair();
    m_damage.fill(0.0f);
    m_sides.fill(0.0f);
    m_bends.fill({});
    m_engineDamage = 0.0f;
}

const DentField& VehicleDamage::dents() const noexcept {
    return m_dents;
}

ScrapeMap& VehicleDamage::scrapes() noexcept {
    return m_scrapes;
}

const ScrapeMap& VehicleDamage::scrapes() const noexcept {
    return m_scrapes;
}

float VehicleDamage::damageOf(Part part) const noexcept {
    return m_damage[static_cast<std::size_t>(part)];
}

float VehicleDamage::gapeOf(Part part) const noexcept {
    const float over = (damageOf(part) - GAPES_FROM) / (1.0f - GAPES_FROM);
    return m_rig[part].m_widest > 0.0f && part != Part::STEERING_WHEEL ? WIDEST_GAPE * std::max(over, 0.0f) : 0.0f;
}

float VehicleDamage::sagOf(Part part) const noexcept {
    if (part != Part::BUMPER_FRONT && part != Part::BUMPER_REAR) {
        return 0.0f;
    }
    const float over = std::max((damageOf(part) - SAGS_FROM) / (1.0f - SAGS_FROM), 0.0f);
    return std::copysign(DEEPEST_SAG * over, m_sides[static_cast<std::size_t>(part)]);
}

float VehicleDamage::engineDamage() const noexcept {
    return m_engineDamage;
}

const WheelBend& VehicleDamage::bendOf(std::size_t wheel) const noexcept {
    return m_bends[wheel];
}

}  // namespace MakersDozen::Vehicles
