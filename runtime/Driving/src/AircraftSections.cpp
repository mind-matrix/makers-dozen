#include "AircraftSections.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "Junk/Core/Aabb.h"

namespace MakersDozen::Driving {

using Junk::Core::Vec3;
using Junk::Physics::Shape;
using Vehicles::AircraftMeasures;
using Vehicles::PlateMeasures;
using Vehicles::VehicleFrame;

namespace {

/// How thick the tip of a wing is against its root.
constexpr float TIP_THICKNESS = 0.4f;
constexpr float THINNEST = 0.04f;
/// The corners of what counts as the disc of a rotor, how much smaller it is, and half how high.
constexpr std::size_t DISC_CORNERS = 12;
constexpr float DISC_SIZE = 0.97f;
constexpr float DISC_HALF_HEIGHT = 0.07f;
/// The share of the weight of a landplane on its front wheels.
constexpr float ON_FRONT = 0.12f;
/// How high the centre of mass is, between the lowest and the highest point of the fuselage.
constexpr float MASS_HEIGHT = 0.46f;

/// The piece of the fuselage between its slices `first` and `last`, with the propeller at its nose.
std::optional<Shape> fuselageBetween(const AircraftMeasures& aircraft, std::size_t first, std::size_t last) {
    std::vector<Vec3> corners;
    if (aircraft.m_thrust.x <= 0.0f && aircraft.m_thrust.z > aircraft.m_slices[first].m_along) {
        corners.push_back(aircraft.m_thrust);
    }
    for (std::size_t index = first; index <= last; ++index) {
        const Vehicles::FuselageSlice& slice = aircraft.m_slices[index];
        const float half = std::max(slice.m_halfWidth, THINNEST);
        const float middle = 0.5f * (slice.m_low + slice.m_high);
        const float high = std::max(0.5f * (slice.m_high - slice.m_low), THINNEST);
        for (const float up : {-1.0f, 1.0f}) {
            for (const float side : {-1.0f, 1.0f}) {
                corners.push_back({side * 0.6f * half, middle + up * high, slice.m_along});
                corners.push_back({side * half, middle + up * 0.45f * high, slice.m_along});
            }
        }
    }
    return Shape::convexHull(corners);
}

/// A wing on the side `side`, or a fin that is as thick to both sides as `isUpright` has it.
std::optional<Shape> plateOf(const PlateMeasures& plate, float side, bool isUpright) {
    const Vec3 across = isUpright ? Vec3{0.5f, 0.0f, 0.0f} : Vec3{0.0f, 0.5f, 0.0f};
    const Vec3 mirror{side, 1.0f, 1.0f};
    std::vector<Vec3> corners;
    const float root = std::max(plate.m_thick, THINNEST);
    const float tip = std::max(TIP_THICKNESS * plate.m_thick, THINNEST);
    for (const float way : {-1.0f, 1.0f}) {
        corners.push_back((plate.m_rootFront + across * (way * 0.5f * root)) * mirror);
        corners.push_back((plate.m_rootRear + across * (way * 0.3f * root)) * mirror);
        corners.push_back((plate.m_tipFront + across * (way * 0.5f * tip)) * mirror);
        corners.push_back((plate.m_tipRear + across * (way * 0.3f * tip)) * mirror);
    }
    return Shape::convexHull(corners);
}

std::optional<Shape> discOf(const Vec3& middle, float radius) {
    std::vector<Vec3> corners;
    for (std::size_t corner = 0; corner < DISC_CORNERS; ++corner) {
        const float turn = 2.0f * std::numbers::pi_v<float> * static_cast<float>(corner) / DISC_CORNERS;
        for (const float up : {-DISC_HALF_HEIGHT, DISC_HALF_HEIGHT}) {
            corners.push_back(middle + Vec3{radius * std::cos(turn), up, radius * std::sin(turn)});
        }
    }
    return Shape::convexHull(corners);
}

std::optional<Shape> boxOf(const Junk::Core::Aabb& bounds, float side) {
    const Vec3 middle = center(bounds);
    const std::optional<Shape> box = Shape::box(halfExtents(bounds));
    return box.has_value() ? Shape::offset(*box, {side * middle.x, middle.y, middle.z}) : std::nullopt;
}

/// What is around the pieces of floating hulls whose middles are between `from` and `to` to the left.
std::optional<Shape> floatBetween(const VehicleFrame& frame, float from, float to) {
    std::vector<Vec3> corners;
    for (const Vehicles::HullPatch& patch : frame.m_boat.m_patches) {
        if (patch.m_middle.x >= from && patch.m_middle.x <= to) {
            corners.push_back(patch.m_middle);
            corners.push_back(patch.m_middle + Vec3{0.0f, patch.m_height, 0.0f});
        }
    }
    return Shape::convexHull(corners);
}

}  // namespace

std::vector<std::optional<Shape>> aircraftSectionsOf(const VehicleFrame& frame) {
    const AircraftMeasures& aircraft = frame.m_aircraft;
    constexpr std::size_t LAST = Vehicles::FUSELAGE_SLICES - 1;
    std::vector<std::optional<Shape>> sections{
        fuselageBetween(aircraft, 0, LAST / 3),
        fuselageBetween(aircraft, LAST / 3, 2 * LAST / 3),
        fuselageBetween(aircraft, 2 * LAST / 3, LAST)};
    for (const float side : {1.0f, -1.0f}) {
        if (aircraft.m_halfSpan > 0.0f) {
            sections.push_back(plateOf(aircraft.m_wingPlate, side, false));
        }
        sections.push_back(plateOf(aircraft.m_tailPlate, side, false));
        if (!isEmpty(aircraft.m_nacelle)) {
            sections.push_back(boxOf(aircraft.m_nacelle, side));
        }
        if (aircraft.m_finPlate.m_rootFront.x > THINNEST) {
            sections.push_back(plateOf(aircraft.m_finPlate, side, true));
        }
    }
    if (aircraft.m_finPlate.m_rootFront.x <= THINNEST) {
        sections.push_back(plateOf(aircraft.m_finPlate, 1.0f, true));
    }
    if (aircraft.m_rotorRadius > 0.0f) {
        sections.push_back(discOf(aircraft.m_rotor, DISC_SIZE * aircraft.m_rotorRadius));
    }
    if (Vehicles::isSeaplane(frame.m_style)) {
        const float far = aircraft.m_halfSpan;
        const float between = frame.m_style == Vehicles::BodyStyle::FLOATPLANE ? 0.0f : frame.m_halfWidth;
        sections.push_back(floatBetween(frame, between, far));
        sections.push_back(floatBetween(frame, -far, -between));
        if (between > 0.0f) {
            sections.push_back(floatBetween(frame, -between, between));
        }
    }
    return sections;
}

Vec3 aircraftMiddleOf(const VehicleFrame& frame) {
    const AircraftMeasures& aircraft = frame.m_aircraft;
    const float height = std::lerp(std::max(frame.m_sill, 0.0f), frame.m_roofHeight, MASS_HEIGHT);
    if (Vehicles::isHelicopter(frame.m_style)) {
        return {0.0f, height, aircraft.m_rotor.z};
    }
    if (frame.m_axleCount == 0) {
        return {0.0f, height, frame.m_boat.m_buoyancy.z};
    }
    return {0.0f, height, std::lerp(frame.lastAxle().m_along, frame.frontAxle().m_along, ON_FRONT)};
}

}  // namespace MakersDozen::Driving
