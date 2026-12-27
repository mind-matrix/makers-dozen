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

/// The spokes of a rim.
struct Spokes {
    std::size_t m_count = 5;
    /// Half their width at the hub and at the rim, against the radius of the rim.
    float m_atHub = 0.16f;
    float m_atRim = 0.10f;
    /// How far each one leans along the circle, in radians.
    float m_twist = 0.0f;
    /// Whether each one forks into two on its way out.
    bool m_isSplit = false;
};

/// Where the face of a rim is, against half the width of the tyre.
struct Face {
    float m_atHub = 0.45f;
    float m_atRim = 0.72f;
};

Vec3 onWheel(float angle, float radius, float across) {
    return {across, radius * std::cos(angle), radius * std::sin(angle)};
}

void addTyre(MeshDraft& draft, const VehicleFrame& frame, const ShapeDetail& detail) {
    const float radius = frame.m_wheelRadius;
    const float rim = frame.m_rimRadius;
    const float half = 0.5f * frame.m_tyreWidth;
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
MeshDraft farWheelOf(const VehicleFrame& frame, const ShapeDetail& detail) {
    MeshDraft draft;
    const float half = 0.5f * frame.m_tyreWidth;
    const float shoulder = frame.m_wheelRadius;
    const std::array tyre{
        LathePoint{frame.m_rimRadius, -half},
        LathePoint{shoulder, -0.8f * half},
        LathePoint{shoulder, 0.8f * half},
        LathePoint{frame.m_rimRadius, half}};
    draft.addLathe({}, OUTWARDS, tyre, detail.m_wheelSegments, {Finish::RUBBER});
    const std::array rim{LathePoint{frame.m_rimRadius, 0.9f * half, 0.7f}, LathePoint{0.0f, 0.6f * half, 0.7f}};
    draft.addLathe({}, OUTWARDS, rim, detail.m_wheelSegments, {Finish::RIM});
    return draft;
}

/// The barrel of a rim, open to the outside, with its flange.
void addBarrel(MeshDraft& draft, const VehicleFrame& frame, const ShapeDetail& detail, bool isDeep) {
    const float rim = frame.m_rimRadius;
    const float half = 0.5f * frame.m_tyreWidth;
    const float lip = isDeep ? 0.94f : 0.90f;
    const std::array outline{
        LathePoint{rim + 0.004f, 0.84f * half},
        LathePoint{rim + 0.002f, lip * half},
        LathePoint{rim - 0.012f, lip * half},
        LathePoint{rim - 0.020f, (lip - 0.10f) * half},
        LathePoint{rim - 0.030f, 0.0f, 0.5f},
        LathePoint{rim - 0.030f, -0.80f * half, 0.2f}};
    draft.addLathe({}, OUTWARDS, outline, detail.m_wheelSegments, {Finish::RIM});
    const std::array back{LathePoint{rim - 0.02f, -0.80f * half, 0.2f}, LathePoint{0.0f, -0.80f * half, 0.2f}};
    draft.addLathe({}, OUTWARDS, back, detail.m_wheelSegments / 2, {Finish::UNDERBODY});
}

/// One arm of a rim, along `angle`, with its sides bent back.
void addArm(
    MeshDraft& draft,
    const VehicleFrame& frame,
    const ShapeDetail& detail,
    Face face,
    float angle,
    float twist,
    std::array<float, 2> halves,
    std::array<float, 2> reach) {
    const float rim = frame.m_rimRadius;
    const float half = 0.5f * frame.m_tyreWidth;
    const bool isFine = detail.m_wheelSegments >= 32;
    const auto along = evenly(0.0f, 1.0f, detail.m_wheelSegments >= 20 ? 5 : 1);
    const auto surface = [&](float share, float side) {
        const float radius = std::lerp(reach[0], reach[1], share) * rim;
        const float wide = std::lerp(halves[0], halves[1], share) * rim;
        const float arch = std::lerp(face.m_atHub, face.m_atRim, share * share) * half;
        const float edge = std::abs(side);
        const float deep = edge > 1.0f ? 0.028f : 0.004f * edge * edge;
        const float at = angle + twist * share + std::min(edge, 1.0f) * std::copysign(wide / radius, side);
        const Vec3 out = onWheel(at, 1.0f, 0.0f);
        const Vec3 sideways{0.0f, -out.z, out.y};
        const Vec3 normal =
            edge > 1.0f ? sideways * std::copysign(1.0f, side) : normalize(OUTWARDS + sideways * (0.35f * side));
        return SheetPoint{onWheel(at, radius, arch - deep), normal, {share, side}, edge > 1.0f ? 0.5f : 1.0f};
    };
    draft.add(Sheet{along, isFine ? evenly(-1.0f, 1.0f, 4) : evenly(-1.0f, 1.0f, 1), surface}, {Finish::RIM});
    if (detail.m_wheelSegments >= 20) {
        for (const float side : {-1.0f, 1.0f}) {
            const auto flank = [&](float share, float down) {
                SheetPoint point = surface(share, side);
                point.m_normal = surface(share, 2.0f * side).m_normal;
                point.m_position.x -= 0.030f * down;
                point.m_shade = 1.0f - 0.6f * down;
                return point;
            };
            draft.add(Sheet{along, std::array{0.0f, 1.0f}, flank}, {Finish::RIM});
        }
    }
}

void addSpokes(
    MeshDraft& draft,
    const VehicleFrame& frame,
    const ShapeDetail& detail,
    Face face,
    const Spokes& spokes) {
    constexpr float HUB = 0.20f;
    constexpr float FORK = 0.50f;
    constexpr float RIM = 0.965f;
    for (std::size_t index = 0; index < spokes.m_count; ++index) {
        const float angle = TURN * static_cast<float>(index) / static_cast<float>(spokes.m_count);
        if (!spokes.m_isSplit) {
            addArm(draft, frame, detail, face, angle, spokes.m_twist, {spokes.m_atHub, spokes.m_atRim}, {HUB, RIM});
            continue;
        }
        const float fork = 0.16f;
        const Face inner{face.m_atHub, std::lerp(face.m_atHub, face.m_atRim, FORK * FORK)};
        const Face outer{inner.m_atRim, face.m_atRim};
        addArm(draft, frame, detail, inner, angle, 0.0f, {spokes.m_atHub, spokes.m_atHub}, {HUB, FORK});
        for (const float side : {-1.0f, 1.0f}) {
            addArm(
                draft,
                frame,
                detail,
                outer,
                angle + side * 0.5f * fork,
                side * 0.5f * fork,
                {0.6f * spokes.m_atHub, spokes.m_atRim},
                {FORK - 0.03f, RIM});
        }
    }
}

/// The middle of a rim with its cap and nuts.
void addCentre(MeshDraft& draft, const VehicleFrame& frame, const ShapeDetail& detail, Face face, std::size_t nuts) {
    const float half = 0.5f * frame.m_tyreWidth;
    const float at = face.m_atHub * half;
    const float hub = 0.27f * frame.m_rimRadius;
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
void addPressedDisc(MeshDraft& draft, const VehicleFrame& frame, const ShapeDetail& detail) {
    const float rim = frame.m_rimRadius;
    const float half = 0.5f * frame.m_tyreWidth;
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

float twinDistance(const VehicleFrame& frame) noexcept {
    return frame.m_tyreWidth + TWIN_GAP;
}

MeshDraft wheelOf(const VehicleRecipe& recipe, const VehicleFrame& frame, const ShapeDetail& detail) {
    if (detail.m_isFar) {
        return farWheelOf(frame, detail);
    }
    MeshDraft draft;
    addTyre(draft, frame, detail);
    addBarrel(draft, frame, detail, recipe.m_rim == Rim::DEEP_DISH);
    Face face;
    switch (recipe.m_rim) {
        case Rim::STEEL:
            addPressedDisc(draft, frame, detail);
            addCentre(draft, frame, detail, {0.42f, 0.42f}, 5);
            return draft;
        case Rim::SPLIT_SPOKE:
            addSpokes(
                draft, frame, detail, face, {.m_count = 7, .m_atHub = 0.10f, .m_atRim = 0.045f, .m_isSplit = true});
            break;
        case Rim::MULTI_SPOKE:
            addSpokes(draft, frame, detail, face, {.m_count = 14, .m_atHub = 0.055f, .m_atRim = 0.040f});
            break;
        case Rim::TURBINE:
            face = {0.62f, 0.78f};
            addSpokes(
                draft, frame, detail, face, {.m_count = 18, .m_atHub = 0.030f, .m_atRim = 0.090f, .m_twist = 0.45f});
            break;
        case Rim::DEEP_DISH:
            face = {0.05f, 0.12f};
            addSpokes(draft, frame, detail, face, {.m_count = 6, .m_atHub = 0.17f, .m_atRim = 0.13f});
            break;
        case Rim::FIVE_SPOKE:
        case Rim::COUNT:
            addSpokes(draft, frame, detail, face, {.m_count = 5, .m_atHub = 0.19f, .m_atRim = 0.12f});
            break;
    }
    addCentre(draft, frame, detail, face, recipe.m_rim == Rim::DEEP_DISH ? 6 : 5);
    return draft;
}

MeshDraft hubOf(const VehicleFrame& frame, const ShapeDetail& detail) {
    MeshDraft draft;
    const float disc = 0.80f * frame.m_rimRadius;
    const float at = -0.18f * frame.m_tyreWidth;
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
