#include "CycleSections.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

using Junk::Core::Vec3;
using Junk::Physics::Shape;
using Vehicles::Axle;
using Vehicles::VehicleFrame;

namespace {

/// How thick the handlebars are, and how far the shapes stay inside what they stand for, in metres.
constexpr float BAR_HALF = 0.03f;
constexpr float INSET = 0.01f;
/// The narrowest that a shape is to each side, in metres.
constexpr float NARROWEST = 0.02f;
/// How many edges the upper half of a wheel has.
constexpr int WHEEL_EDGES = 6;

/// Adds the corners at both sides, `half` away from the middle.
void addPair(std::vector<Vec3>& corners, float half, float up, float along) {
    corners.push_back({half, up, along});
    corners.push_back({-half, up, along});
}

/// From the engine up to the saddle and ahead to the head of the fork.
std::optional<Shape> bodyOf(const VehicleFrame& frame) {
    const Vehicles::CycleMeasures& cycle = frame.m_cycle;
    const float half = std::max(cycle.m_halfBody, NARROWEST);
    const float front = frame.frontAxle().m_along - frame.frontAxle().m_wheelRadius;
    const float rear = frame.lastAxle().m_along + frame.lastAxle().m_wheelRadius;
    std::vector<Vec3> corners;
    addPair(corners, 0.6f * half, frame.m_sill, std::max(front, rear + 0.1f));
    addPair(corners, 0.6f * half, frame.m_sill, rear);
    addPair(corners, half, cycle.m_saddle.y - INSET, cycle.m_saddle.z + 0.2f);
    addPair(corners, half, cycle.m_saddle.y - INSET, cycle.m_saddle.z - 0.2f);
    addPair(corners, 0.4f * half, cycle.m_head.y, cycle.m_head.z);
    return Shape::convexHull(corners);
}

std::optional<Shape> barsOf(const VehicleFrame& frame) {
    const Vehicles::CycleMeasures& cycle = frame.m_cycle;
    std::vector<Vec3> corners;
    for (const float side : {-1.0f, 1.0f}) {
        addPair(corners, cycle.m_grip.x + 0.065f, cycle.m_grip.y + side * BAR_HALF, cycle.m_grip.z);
        addPair(corners, 0.05f, cycle.m_head.y - 0.05f, cycle.m_head.z + side * BAR_HALF);
    }
    addPair(corners, 0.05f, frame.m_roofHeight - INSET, cycle.m_grip.z);
    return Shape::convexHull(corners);
}

/// The upper half of the wheels of an axle, reaching `ahead` and `behind` its middle.
std::optional<Shape> wheelsOf(const Axle& axle, float ahead, float behind) {
    const float half =
        axle.m_isSingle ? std::max(0.5f * axle.m_tyreWidth, NARROWEST) : axle.m_across + 0.5f * axle.m_tyreWidth;
    std::vector<Vec3> corners;
    for (int edge = 0; edge <= WHEEL_EDGES; ++edge) {
        const float angle = std::numbers::pi_v<float> * static_cast<float>(edge) / static_cast<float>(WHEEL_EDGES);
        const float along = std::cos(angle) * (edge * 2 < WHEEL_EDGES ? ahead : behind);
        addPair(corners, half - INSET, axle.m_wheelRadius * (1.0f + std::sin(angle)), axle.m_along + along);
    }
    return Shape::convexHull(corners);
}

}  // namespace

std::vector<std::optional<Shape>> cycleSectionsOf(const VehicleFrame& frame) {
    const Axle& front = frame.frontAxle();
    const Axle& rear = frame.lastAxle();
    return {
        bodyOf(frame),
        barsOf(frame),
        wheelsOf(front, frame.m_nose - front.m_along - INSET, front.m_wheelRadius),
        wheelsOf(rear, rear.m_wheelRadius, rear.m_along - frame.m_tail - INSET)};
}

}  // namespace MakersDozen::Driving
