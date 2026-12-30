#include "RotorHead.h"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Dress HEAD_DARK = own(0x3A3D40);
constexpr Dress HEAD_BRIGHT = metal(Metal::ALUMINIUM);

/// The way of the blade `index` of `count` around the axis that points up.
Vec3 armOf(std::size_t index, std::size_t count) {
    const float angle = TURN * static_cast<float>(index) / static_cast<float>(count);
    return {std::sin(angle), 0.0f, std::cos(angle)};
}

}  // namespace

void addRotorHead(AircraftDraft& aircraft, const RotorHead& head) {
    const ShapeDetail& detail = aircraft.m_detail;
    const std::size_t segments = aircraft.pieces(24, 6);
    const Vec3& middle = head.m_middle;
    const float mast = head.m_mast;
    addRod(
        aircraft[Part::BODY],
        {middle.x, head.m_roof - 0.05f, middle.z},
        middle - UP * 0.04f,
        {1.15f * mast, mast},
        segments,
        metal(Metal::STEEL));
    MeshDraft& draft = aircraft[Part::ROTOR];
    const float wide = 0.30f * head.m_reach;
    const std::array drum{
        LathePoint{0.0f, -0.075f},
        LathePoint{1.5f * mast, -0.075f},
        LathePoint{wide, -0.045f},
        LathePoint{wide, 0.045f},
        LathePoint{1.3f * mast, 0.075f},
        LathePoint{0.0f, 0.085f}};
    draft.addLathe(middle, UP, drum, segments, HEAD_DARK);
    if (head.m_hasCap) {
        const float cap = 0.52f * head.m_reach;
        const std::array dome{
            LathePoint{0.0f, 0.07f, 0.5f},
            LathePoint{0.94f * cap, 0.085f, 0.6f},
            LathePoint{cap, 0.11f},
            LathePoint{0.88f * cap, 0.16f},
            LathePoint{0.55f * cap, 0.215f},
            LathePoint{0.0f, 0.235f}};
        draft.addSmoothLathe(middle, UP, dome, segments, HEAD_DARK);
    }
    const float swash = std::max(0.62f * (head.m_roof - middle.y), -0.42f);
    if (detail.m_hasMarks) {
        const std::array ring{
            LathePoint{1.05f * mast, swash - 0.03f},
            LathePoint{0.78f * wide, swash - 0.03f},
            LathePoint{0.92f * wide, swash},
            LathePoint{0.78f * wide, swash + 0.035f},
            LathePoint{1.05f * mast, swash + 0.05f}};
        draft.addLathe(middle, UP, ring, segments, HEAD_BRIGHT);
    }
    for (std::size_t blade = 0; blade < head.m_blades; ++blade) {
        const Vec3 way = armOf(blade, head.m_blades);
        const Vec3 aside{way.z, 0.0f, -way.x};
        const Quat turn = Quat::fromAxisAngle(UP, std::atan2(way.x, way.z));
        draft.addBox(
            middle + way * (0.55f * head.m_reach),
            {0.105f * head.m_reach, 0.030f, 0.42f * head.m_reach},
            0.012f,
            detail.m_edgeSteps,
            HEAD_DARK,
            turn);
        if (!detail.m_hasMarks) {
            continue;
        }
        const Vec3 cuff = middle + way * (0.80f * head.m_reach);
        addRod(
            draft,
            cuff - way * (0.10f * head.m_reach),
            cuff + way * (0.20f * head.m_reach),
            {0.062f, 0.052f},
            aircraft.pieces(12, 5),
            HEAD_BRIGHT);
        const Vec3 horn = middle + way * (0.52f * head.m_reach) + aside * (0.20f * head.m_reach);
        addRod(draft, cuff, horn, {0.020f, 0.017f}, aircraft.pieces(8, 4), HEAD_BRIGHT);
        const Vec3 low = middle + way * (0.17f * head.m_reach) + aside * (0.12f * head.m_reach) + UP * swash;
        addRod(draft, low, horn, {0.013f, 0.013f}, aircraft.pieces(8, 4), HEAD_BRIGHT);
        addRod(
            draft,
            middle + UP * swash + (low - middle - UP * swash) * 0.6f,
            low + UP * 0.01f,
            {0.018f, 0.015f},
            aircraft.pieces(8, 4),
            HEAD_BRIGHT);
        const Vec3 damper = middle + way * (0.62f * head.m_reach) - aside * (0.17f * head.m_reach) + UP * 0.02f;
        addRod(
            draft,
            middle + way * (0.24f * head.m_reach) - aside * (0.18f * head.m_reach) + UP * 0.02f,
            damper,
            {0.030f, 0.024f},
            aircraft.pieces(10, 4),
            HEAD_DARK);
        addRod(draft, damper, cuff, {0.016f, 0.016f}, aircraft.pieces(8, 4), HEAD_BRIGHT);
        if (detail.m_hasTrifles) {
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 bolt = cuff + way * (0.12f * head.m_reach) + aside * (0.026f * side) + UP * 0.045f;
                addBolt(draft, detail, bolt, UP, 0.014f);
            }
        }
    }
}

void addTailHead(AircraftDraft& aircraft, const Vec3& middle, const Vec3& inner, float reach, std::size_t blades) {
    const std::size_t segments = aircraft.pieces(16, 5);
    const Vec3 out = normalize(middle - inner);
    addRod(aircraft[Part::TAIL], inner, middle - out * 0.03f, {0.045f, 0.035f}, segments, metal(Metal::STEEL));
    MeshDraft& draft = aircraft[Part::TAIL_ROTOR];
    addRod(draft, middle - out * 0.045f, middle + out * 0.05f, {0.075f, 0.055f}, segments, HEAD_DARK);
    addRod(draft, middle + out * 0.05f, middle + out * 0.11f, {0.030f, 0.026f}, segments, HEAD_BRIGHT);
    for (std::size_t blade = 0; blade < blades; ++blade) {
        const float angle = TURN * static_cast<float>(blade) / static_cast<float>(blades);
        const Vec3 way{0.0f, std::cos(angle), std::sin(angle)};
        addRod(draft, middle, middle + way * reach, {0.034f, 0.026f}, aircraft.pieces(8, 4), HEAD_BRIGHT);
    }
}

void addShroud(AircraftDraft& aircraft, const Vec3& middle, float radius, float deep, Dress dress) {
    MeshDraft& tail = aircraft[Part::TAIL];
    const float outer = 1.42f * radius;
    const std::array ring{
        LathePoint{1.10f * radius, -deep},
        LathePoint{1.02f * radius, -0.75f * deep, 0.75f},
        LathePoint{1.02f * radius, 0.75f * deep, 0.75f},
        LathePoint{1.10f * radius, deep}};
    const std::size_t segments = aircraft.pieces(48, 10);
    const std::array shell{
        LathePoint{1.10f * radius, -deep},
        LathePoint{1.30f * radius, -0.88f * deep},
        LathePoint{outer, -0.30f * deep},
        LathePoint{outer, 0.30f * deep},
        LathePoint{1.30f * radius, 0.88f * deep},
        LathePoint{1.10f * radius, deep}};
    tail.addSmoothLathe(middle, LEFT, shell, segments, dress);
    const std::array<LathePoint, 4> inside{ring[3], ring[2], ring[1], ring[0]};
    tail.addSmoothLathe(middle, LEFT, inside, segments, dress);
    const std::array pot{
        LathePoint{0.0f, 0.15f * deep},
        LathePoint{0.26f * radius, 0.15f * deep},
        LathePoint{0.24f * radius, 0.85f * deep},
        LathePoint{0.0f, 1.0f * deep}};
    tail.addLathe(middle, LEFT, pot, aircraft.pieces(20, 6), dress);
    for (const float turn : {0.07f, 0.40f, 0.735f}) {
        const Vec3 way{0.0f, std::cos(TURN * turn), std::sin(TURN * turn)};
        addRod(
            tail,
            middle + LEFT * (0.45f * deep) + way * (0.18f * radius),
            middle + LEFT * (0.45f * deep) + way * (1.08f * radius),
            {0.030f, 0.024f},
            aircraft.pieces(8, 4),
            dress);
    }
}

}  // namespace MakersDozen::Vehicles
