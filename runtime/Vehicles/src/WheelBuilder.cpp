#include "WheelBuilder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 OUTWARDS{1.0f, 0.0f, 0.0f};
constexpr float TWIN_GAP = 0.04f;
constexpr float NUT_CIRCLE = 0.052f;

/// How dark the sides of the spokes and the barrel behind them are.
constexpr float POCKET_SHADE = 0.28f;
constexpr float POCKET_DEPTH = 0.052f;
/// How much wider a spoke is where it meets the rim, and how much of its length that takes.
constexpr float FLARE = 0.75f;
constexpr float FLARES_OVER = 0.16f;

/// The spokes of a rim.
struct Spokes {
    std::size_t m_count = 5;
    /// Half their width at the hub and at the rim, against the radius of the rim.
    float m_atHub = 0.16f;
    float m_atRim = 0.10f;
    /// How far each one leans along the circle, in radians.
    float m_twist = 0.0f;
    /// How far apart the two arms are that each one forks into, in radians at the hub and at the rim. 0 for one arm.
    std::array<float, 2> m_fork{};
    /// How deep the groove along the middle of each one is, in metres.
    float m_groove = 0.0f;
};

/// One arm of a rim: its angle, and at both ends half its width and its place against the radius of the rim.
struct Arm {
    float m_angle = 0.0f;
    float m_twist = 0.0f;
    std::array<float, 2> m_halves{};
    std::array<float, 2> m_reach{0.20f, 0.968f};
    float m_groove = 0.0f;
};

/// Where the face of a rim is, against half the width of the tyre.
struct Face {
    float m_atHub = 0.42f;
    float m_atRim = 0.84f;
};

Vec3 onWheel(float angle, float radius, float across) {
    return {across, radius * std::cos(angle), radius * std::sin(angle)};
}

void addTyre(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail) {
    const float radius = axle.m_wheelRadius;
    const float rim = axle.m_rimRadius;
    const float half = 0.5f * axle.m_tyreWidth;
    const float wall = radius - rim;
    std::vector<LathePoint> outline;
    if (detail.m_wheelSegments >= 20) {
        outline = {
            {rim, -0.84f * half, 0.6f},
            {rim + 0.10f * wall, -0.94f * half},
            {rim + 0.48f * wall, -half},
            {radius - 0.16f * wall, -0.95f * half},
            {radius - 0.035f * wall, -0.84f * half},
            {radius, -0.70f * half},
            {radius, 0.70f * half},
            {radius - 0.035f * wall, 0.84f * half},
            {radius - 0.16f * wall, 0.95f * half},
            {rim + 0.48f * wall, half},
            {rim + 0.10f * wall, 0.94f * half},
            {rim, 0.84f * half, 0.6f}};
    } else {
        outline = {
            {rim, -0.9f * half},
            {radius - 0.1f * wall, -half},
            {radius, -0.72f * half},
            {radius, 0.72f * half},
            {radius - 0.1f * wall, half},
            {rim, 0.9f * half}};
    }
    draft.addSmoothLathe({}, OUTWARDS, outline, detail.m_wheelSegments, {Finish::RUBBER});
}

/// A tyre and a rim of a few flat faces.
MeshDraft farWheelOf(const Axle& axle, const ShapeDetail& detail) {
    MeshDraft draft;
    const float half = 0.5f * axle.m_tyreWidth;
    const float shoulder = axle.m_wheelRadius;
    const std::array tyre{
        LathePoint{axle.m_rimRadius, -half},
        LathePoint{shoulder, -0.8f * half},
        LathePoint{shoulder, 0.8f * half},
        LathePoint{axle.m_rimRadius, half}};
    draft.addLathe({}, OUTWARDS, tyre, detail.m_wheelSegments, {Finish::RUBBER});
    const std::array rim{LathePoint{axle.m_rimRadius, 0.9f * half, 0.5f}, LathePoint{0.0f, 0.6f * half, 0.5f}};
    draft.addLathe({}, OUTWARDS, rim, detail.m_wheelSegments, {Finish::RIM});
    return draft;
}

/// The barrel of a rim, open to the outside, with its flange.
void addBarrel(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail, bool isDeep) {
    const float rim = axle.m_rimRadius;
    const float half = 0.5f * axle.m_tyreWidth;
    const float lip = isDeep ? 0.94f : 0.90f;
    const float inside = isDeep ? 1.0f : POCKET_SHADE;
    const std::array flange{
        LathePoint{rim + 0.005f, 0.84f * half},
        LathePoint{rim + 0.003f, lip * half},
        LathePoint{rim - 0.009f, lip * half},
        LathePoint{rim - 0.014f, (lip - 0.05f) * half}};
    draft.addLathe({}, OUTWARDS, flange, detail.m_wheelSegments, {Finish::RIM});
    const std::array barrel{
        LathePoint{rim - 0.014f, (lip - 0.05f) * half, isDeep ? 1.0f : 0.8f},
        LathePoint{rim - 0.022f, (lip - 0.20f) * half, inside},
        LathePoint{rim - 0.030f, 0.0f, 0.8f * inside},
        LathePoint{rim - 0.030f, -0.80f * half, 0.2f}};
    draft.addLathe({}, OUTWARDS, barrel, detail.m_wheelSegments, {Finish::RIM});
    const std::array back{LathePoint{rim - 0.02f, -0.80f * half, 0.2f}, LathePoint{0.0f, -0.80f * half, 0.2f}};
    draft.addLathe({}, OUTWARDS, back, detail.m_wheelSegments / 2, {Finish::UNDERBODY});
}

/// An arm with bevelled edges and dark sides.
void addArm(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail, Face face, const Arm& arm) {
    constexpr float BEVEL = 0.80f;
    const float rim = axle.m_rimRadius;
    const float half = 0.5f * axle.m_tyreWidth;
    const bool isFine = detail.m_wheelSegments >= 32;
    const bool isPlain = detail.m_wheelSegments < 20;
    const auto along = evenly(0.0f, 1.0f, isFine ? 9 : isPlain ? 1 : 4);
    const auto surface = [&](float share, float side) {
        const float radius = std::lerp(arm.m_reach[0], arm.m_reach[1], share) * rim;
        const float place = (radius / rim - 0.20f) / 0.768f;
        const float waist = 1.0f - 0.20f * std::sin(0.5f * TURN * share);
        const float flare = 1.0f + FLARE * std::pow(std::max(place - 1.0f + FLARES_OVER, 0.0f) / FLARES_OVER, 2.0f);
        const float wide = std::lerp(arm.m_halves[0], arm.m_halves[1], share) * rim * waist * flare;
        const float height = std::lerp(face.m_atHub, face.m_atRim, std::pow(std::max(place, 0.0f), 1.6f)) * half;
        const float edge = std::abs(side);
        const float bevel = edge > BEVEL ? 0.006f : 0.0f;
        const float groove = edge < 0.5f ? arm.m_groove : 0.0f;
        const float at = arm.m_angle + arm.m_twist * share + side * wide / radius;
        const Vec3 out = onWheel(at, 1.0f, 0.0f);
        const Vec3 sideways{0.0f, -out.z, out.y};
        const float lean = edge > BEVEL ? 1.1f : edge > 0.5f && arm.m_groove > 0.0f ? -0.7f : 0.0f;
        const Vec3 normal = normalize(OUTWARDS + sideways * (lean * std::copysign(1.0f, side)) - out * 0.12f);
        return SheetPoint{onWheel(at, radius, height - bevel - groove), normal, {share, side}};
    };
    const std::vector<float> across = !isFine               ? std::vector{-1.0f, 1.0f}
                                      : arm.m_groove > 0.0f ? std::vector{-1.0f, -0.78f, -0.45f, 0.45f, 0.78f, 1.0f}
                                                            : std::vector{-1.0f, -0.78f, 0.78f, 1.0f};
    draft.add(Sheet{along, across, surface}, {Finish::RIM});
    if (isPlain) {
        return;
    }
    for (const float side : {-1.0f, 1.0f}) {
        const auto flank = [&](float share, float down) {
            SheetPoint point = surface(share, side);
            const float length = std::hypot(point.m_position.y, point.m_position.z);
            point.m_normal = Vec3{0.0f, -point.m_position.z, point.m_position.y} * (side / length);
            point.m_position.x -= POCKET_DEPTH * down;
            point.m_shade = std::lerp(0.55f, POCKET_SHADE, down);
            return point;
        };
        draft.add(Sheet{along, std::array{0.0f, 1.0f}, flank}, {Finish::RIM});
    }
}

void addSpokes(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail, Face face, const Spokes& spokes) {
    for (std::size_t index = 0; index < spokes.m_count; ++index) {
        Arm arm{
            TURN * static_cast<float>(index) / static_cast<float>(spokes.m_count),
            spokes.m_twist,
            {spokes.m_atHub, spokes.m_atRim}};
        arm.m_groove = spokes.m_groove;
        if (spokes.m_fork[1] <= 0.0f) {
            addArm(draft, axle, detail, face, arm);
            continue;
        }
        const float middle = arm.m_angle;
        for (const float side : {-0.5f, 0.5f}) {
            arm.m_angle = middle + side * spokes.m_fork[0];
            arm.m_twist = spokes.m_twist + side * (spokes.m_fork[1] - spokes.m_fork[0]);
            addArm(draft, axle, detail, face, arm);
        }
    }
}

/// Crossed wires from both ends of the hub to the barrel.
void addWires(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail, Face face) {
    constexpr float FINEST = 40.0f;
    const float half = 0.5f * axle.m_tyreWidth;
    const std::size_t count = detail.m_wheelSegments / 4 * 4;
    const float thickness = 0.0024f * std::sqrt(FINEST / static_cast<float>(count));
    for (std::size_t index = 0; index < count; ++index) {
        const float angle = TURN * (static_cast<float>(index) + 0.5f) / static_cast<float>(count);
        const bool isOuter = index % 2 == 0;
        const float twist = (index / 2) % 2 == 0 ? 0.80f : -0.80f;
        const Vec3 from =
            onWheel(angle + twist, 0.22f * axle.m_rimRadius, (isOuter ? 0.95f * face.m_atHub : -0.15f) * half);
        const Vec3 to = onWheel(angle, axle.m_rimRadius - 0.016f, (isOuter ? 0.62f : 0.30f) * half);
        draft.addTube(std::array{from, to}, thickness, 3, {Finish::STEEL});
    }
}

/// The middle of a rim with its cap and nuts.
void addCentre(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail, Face face, std::size_t nuts) {
    const float half = 0.5f * axle.m_tyreWidth;
    const float at = face.m_atHub * half;
    const float hub = 0.27f * axle.m_rimRadius;
    const std::array outline{
        LathePoint{hub, at - 0.030f, 0.5f},
        LathePoint{hub, at - 0.002f},
        LathePoint{hub - 0.006f, at + 0.003f},
        LathePoint{0.030f, at + 0.004f},
        LathePoint{0.028f, at + 0.012f},
        LathePoint{0.0f, at + 0.014f}};
    draft.addLathe({}, OUTWARDS, outline, detail.m_wheelSegments / 2, {Finish::RIM});
    if (!detail.m_hasTrifles) {
        return;
    }
    for (std::size_t index = 0; index < nuts; ++index) {
        const float angle = TURN * (static_cast<float>(index) + 0.5f) / static_cast<float>(nuts);
        const float circle = std::min(NUT_CIRCLE, 0.8f * hub);
        const std::array nut{
            LathePoint{0.0095f, at - 0.002f, 0.6f}, LathePoint{0.0085f, at + 0.013f}, LathePoint{0.0f, at + 0.014f}};
        draft.addLathe(onWheel(angle, circle, 0.0f), OUTWARDS, nut, 6, {Finish::STEEL});
    }
}

/// A pressed disc with round holes near its edge.
void addPressedDisc(MeshDraft& draft, const Axle& axle, const ShapeDetail& detail) {
    const float rim = axle.m_rimRadius;
    const float half = 0.5f * axle.m_tyreWidth;
    const std::array outline{
        LathePoint{0.965f * rim, 0.40f * half, 0.6f},
        LathePoint{0.82f * rim, 0.50f * half},
        LathePoint{0.58f * rim, 0.62f * half},
        LathePoint{0.40f * rim, 0.38f * half},
        LathePoint{0.20f * rim, 0.42f * half}};
    draft.addSmoothLathe({}, OUTWARDS, outline, detail.m_wheelSegments, {Finish::RIM});
    if (detail.m_wheelSegments < 20) {
        return;
    }
    constexpr std::size_t HOLES = 10;
    for (std::size_t index = 0; index < HOLES; ++index) {
        const float angle = TURN * static_cast<float>(index) / static_cast<float>(HOLES);
        const Vec3 middle = onWheel(angle, 0.75f * rim, 0.548f * half);
        const std::array hole{LathePoint{0.080f * rim, 0.002f, 0.3f}, LathePoint{0.0f, 0.002f, 0.2f}};
        draft.addLathe(
            middle,
            normalize(Vec3{1.0f, 0.1f * std::cos(angle), 0.1f * std::sin(angle)}),
            hole,
            10,
            {Finish::UNDERBODY});
    }
}

}  // namespace

float twinDistance(const Axle& axle) noexcept {
    return axle.m_tyreWidth + TWIN_GAP;
}

MeshDraft wheelOf(const VehicleRecipe& recipe, const Axle& axle, const ShapeDetail& detail) {
    if (detail.m_isFar) {
        return farWheelOf(axle, detail);
    }
    MeshDraft draft;
    addTyre(draft, axle, detail);
    addBarrel(draft, axle, detail, recipe.m_rim == Rim::DEEP_DISH);
    Face face;
    switch (recipe.m_rim) {
        case Rim::STEEL:
            addPressedDisc(draft, axle, detail);
            addCentre(draft, axle, detail, {0.42f, 0.42f}, 5);
            return draft;
        case Rim::SPLIT_SPOKE:
            addSpokes(draft, axle, detail, face, {5, 0.085f, 0.062f, 0.0f, {0.30f, 0.50f}});
            break;
        case Rim::MULTI_SPOKE:
            addSpokes(draft, axle, detail, face, {10, 0.050f, 0.030f, 0.0f, {0.20f, 0.20f}});
            break;
        case Rim::TURBINE:
            face = {0.50f, 0.80f};
            addSpokes(draft, axle, detail, face, {5, 0.085f, 0.055f, 0.32f, {0.42f, 0.42f}});
            break;
        case Rim::DEEP_DISH:
            face = {0.05f, 0.12f};
            addSpokes(draft, axle, detail, face, {6, 0.17f, 0.13f, 0.0f, {}, 0.010f});
            break;
        case Rim::WIRE:
            addWires(draft, axle, detail, face);
            break;
        case Rim::FIVE_SPOKE:
        case Rim::COUNT:
            addSpokes(draft, axle, detail, face, {5, 0.185f, 0.120f, 0.0f, {}, 0.009f});
            break;
    }
    addCentre(draft, axle, detail, face, recipe.m_rim == Rim::DEEP_DISH ? 6 : 5);
    return draft;
}

MeshDraft hubOf(const Axle& axle, const ShapeDetail& detail) {
    MeshDraft draft;
    const float disc = 0.80f * axle.m_rimRadius;
    const float at = -0.18f * axle.m_tyreWidth;
    const std::array outline{
        LathePoint{disc, at - 0.012f, 0.5f},
        LathePoint{disc, at + 0.012f, 0.8f},
        LathePoint{0.55f * disc, at + 0.012f, 0.7f},
        LathePoint{0.54f * disc, at + 0.035f, 0.6f},
        LathePoint{0.0f, at + 0.035f, 0.6f}};
    draft.addLathe({}, OUTWARDS, outline, detail.m_wheelSegments, {Finish::DISC});
    if (detail.m_wheelSegments >= 20) {
        const Quat turn = Quat::fromAxisAngle(OUTWARDS, -0.35f);
        const Vec3 middle = rotate(turn, Vec3{at, 0.0f, -0.80f * disc});
        draft.addBox(middle, {0.042f, 0.34f * disc, 0.19f * disc}, 0.014f, 2, {Finish::CALIPER}, turn, 0.8f);
    }
    return draft;
}

}  // namespace MakersDozen::Vehicles
