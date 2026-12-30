#include "HullSections.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

using Junk::Core::Vec3;
using Junk::Physics::Shape;
using Vehicles::BodyStyle;
using Vehicles::VehicleFrame;

namespace {

/// How thick a mast counts as to each side, and the narrowest that a shape is, in metres.
constexpr float MAST = 0.05f;
constexpr float NARROWEST = 0.03f;
/// The share of the length of a hull that counts as its stern.
constexpr float STERN = 0.15f;
/// Half the measures of a motor that hangs on the stern, seen from behind, and how far it reaches above the stern.
constexpr float MOTOR = 0.18f;
constexpr float ABOVE_STERN = 0.2f;

/// Adds the corners at both sides of `middle`, `half` away from it.
void addPair(std::vector<Vec3>& corners, float middle, float half, float up, float along) {
    corners.push_back({middle + half, up, along});
    corners.push_back({middle - half, up, along});
}

/// What is around the pieces of the bottom whose middles are at the side `side` of a boat with two hulls, or around all
/// of them for 0.
std::optional<Shape> hullOf(const VehicleFrame& frame, float side) {
    std::vector<Vec3> corners;
    const float tail = frame.m_hullTail;
    const float stern = tail + STERN * (frame.m_nose - tail);
    float inner = frame.m_halfWidth;
    float outer = 0.0f;
    float behind = 0.0f;
    for (const Vehicles::HullPatch& patch : frame.m_boat.m_patches) {
        if (side * patch.m_middle.x < 0.0f) {
            continue;
        }
        corners.push_back(patch.m_middle);
        corners.push_back(patch.m_middle + Vec3{0.0f, patch.m_height, 0.0f});
        inner = std::min(inner, std::abs(patch.m_middle.x));
        outer = std::max(outer, std::abs(patch.m_middle.x));
        if (patch.m_middle.z < stern) {
            behind = std::max(behind, std::abs(patch.m_middle.x));
        }
    }
    const float middle = 0.5f * side * (inner + outer);
    const float beam = std::max(side == 0.0f ? behind : 0.5f * (outer - inner), NARROWEST);
    addPair(corners, middle, NARROWEST, frame.m_waist.at(frame.m_nose), frame.m_nose);
    addPair(corners, middle, beam, frame.m_waist.at(tail), tail);
    addPair(corners, middle, std::max(0.5f * beam, NARROWEST), 0.3f * frame.m_bottom, tail);
    return Shape::convexHull(corners);
}

std::optional<Shape> boxBetween(const Vec3& low, const Vec3& high) {
    const std::optional<Shape> box = Shape::box((high - low) * 0.5f);
    return box.has_value() ? Shape::offset(*box, (high + low) * 0.5f) : std::nullopt;
}

}  // namespace

std::vector<std::optional<Shape>> hullSectionsOf(const VehicleFrame& frame) {
    const Vehicles::BoatMeasures& boat = frame.m_boat;
    std::vector<std::optional<Shape>> sections;
    if (frame.m_style == BodyStyle::CATAMARAN) {
        const float deck = boat.m_mastFoot.y;
        sections = {hullOf(frame, 1.0f), hullOf(frame, -1.0f)};
        sections.push_back(boxBetween(
            {-0.8f * frame.m_halfWidth, deck - 0.08f, 2.0f * boat.m_crew.z - boat.m_mastFoot.z},
            {0.8f * frame.m_halfWidth, deck, boat.m_mastFoot.z}));
    } else {
        sections = {hullOf(frame, 0.0f)};
    }
    if (boat.m_mainSail.m_area > 0.0f) {
        const Vec3 aside{MAST, 0.0f, MAST};
        const Vec3 top{0.0f, boat.m_mastTop.y, boat.m_mastFoot.z};
        sections.push_back(boxBetween(boat.m_mastFoot - aside, top + aside));
    }
    if (frame.m_style == BodyStyle::JET_SKI) {
        sections.push_back(boxBetween(
            {-0.16f, 0.1f, boat.m_crew.z - 0.35f}, {0.16f, frame.m_roofHeight - 0.05f, boat.m_crew.z + 0.75f}));
    }
    if (boat.m_push.z < frame.m_hullTail) {
        const float top = frame.m_waist.at(frame.m_hullTail) + ABOVE_STERN;
        sections.push_back(boxBetween({-MOTOR, boat.m_push.y, boat.m_push.z}, {MOTOR, top, frame.m_hullTail}));
    }
    return sections;
}

}  // namespace MakersDozen::Driving
