#include "FighterParts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "Cockpit.h"
#include "FuselageDress.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float WALL = 0.045f;
constexpr Dress STORE_GREY = own(0x9BA2A8);
constexpr Dress STORE_WHITE = own(0xD9DCDD);

/// The points around `fuselage` at `along`, from its underside back to it.
std::vector<Vec3> ringOn(const Fuselage& fuselage, float along, float proud, std::size_t count) {
    std::vector<Vec3> ring;
    ring.reserve(count + 1);
    for (const float around : evenly(-0.25f, 0.75f, count)) {
        const SheetPoint point = fuselage.faceAt(around, along);
        Vec3 out{point.m_normal.x, point.m_normal.y, 0.0f};
        ring.push_back(point.m_position + normalize(out) * proud);
    }
    return ring;
}

}  // namespace

void addEndWall(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    float along,
    const Vec3& facing,
    Dress dress,
    float proud) {
    const std::vector<Vec3> ring = ringOn(fuselage, along, proud, aircraft.pieces(36, 8));
    const Vec3 middle{0.0f, fuselage.lines().m_waist.at(along), along};
    draft.addStrip(ring, std::vector<Vec3>(ring.size(), middle), facing, dress);
}

void addIntake(AircraftDraft& aircraft, MeshDraft& draft, const Fuselage& duct, float rear, float depth, Dress dress) {
    const float lip = duct.lines().m_nose.m_along;
    const std::size_t around = aircraft.pieces(36, 8);
    duct.addTo(
        draft,
        {.m_first = rear, .m_last = lip, .m_along = aircraft.pieces(18, 4), .m_around = around, .m_dress = dress});
    draft.addStrip(ringOn(duct, lip, 0.0f, around), ringOn(duct, lip, -WALL, around), AHEAD, dress);
    MeshDraft inside;
    const std::array depths{0.0f, 0.18f, 0.45f, 1.0f};
    const std::array shades{0.75f, 0.42f, 0.18f};
    for (std::size_t piece = 0; piece < shades.size(); ++piece) {
        duct.addTo(
            inside,
            {.m_first = lip - depth * depths[piece + 1],
             .m_last = lip - depth * depths[piece],
             .m_along = 1,
             .m_around = around,
             .m_proud = -WALL,
             .m_shade = shades[piece]});
    }
    draft.append(turnedOver(inside, own(0xC9CCCE)));
    addEndWall(aircraft, draft, duct, lip - depth, AHEAD, DARK_ROOM, -WALL);
}

Vec3 belowWing(const Wing& wing, float aside, float chord, float below) {
    return wing.at(wing.shareAside(aside), chord, false) - UP * below;
}

void addPylon(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Wing& wing,
    float aside,
    std::array<float, 2> chord,
    float below) {
    const Vec3 front = belowWing(wing, aside, chord[0], -0.02f);
    const Vec3 rear = belowWing(wing, aside, chord[1], -0.02f);
    const float length = front.z - rear.z;
    const Wing arm(
        {{.m_front = front, .m_chord = length, .m_thick = 0.085f / length},
         {.m_front = {front.x, front.y - below - 0.04f, front.z - 0.16f * length},
          .m_chord = 0.88f * length,
          .m_thick = 0.085f / length}});
    arm.addTo(
        draft, {.m_along = 1, .m_around = aircraft.pieces(6, 2), .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS});
}

void addTank(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& middle, float length, float radius) {
    const std::array<std::array<float, 2>, 13> outline{{
        {-0.50f, 0.02f},
        {-0.47f, 0.22f},
        {-0.40f, 0.52f},
        {-0.30f, 0.80f},
        {-0.18f, 0.97f},
        {-0.10f, 1.00f},
        {0.12f, 1.00f},
        {0.22f, 0.95f},
        {0.32f, 0.78f},
        {0.41f, 0.50f},
        {0.47f, 0.24f},
        {0.495f, 0.08f},
        {0.50f, 0.0f},
    }};
    std::vector<LathePoint> points;
    points.reserve(outline.size());
    for (const auto& [along, wide] : outline) {
        points.push_back({wide * radius, along * length});
    }
    const std::size_t segments = aircraft.pieces(28, 7);
    draft.addSmoothLathe(middle, AHEAD, points, segments, SMALL_SHEETS);
    if (!aircraft.m_detail.m_hasMarks) {
        return;
    }
    for (const float along : {-0.12f, 0.13f}) {
        const std::array band{
            LathePoint{1.006f * radius, along * length - 0.012f}, LathePoint{1.006f * radius, along * length + 0.012f}};
        draft.addLathe(middle, AHEAD, band, segments, own(0x4A4F54));
    }
}

void addMissile(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& middle, float length) {
    const float radius = 0.064f;
    const std::size_t segments = aircraft.pieces(16, 5);
    const float half = 0.5f * length;
    const std::array body{
        LathePoint{0.0f, -half},
        LathePoint{0.92f * radius, -half},
        LathePoint{radius, -half + 0.03f},
        LathePoint{radius, half - 0.30f},
        LathePoint{0.80f * radius, half - 0.12f},
        LathePoint{0.55f * radius, half - 0.03f}};
    draft.addLathe(middle, AHEAD, body, segments, STORE_WHITE);
    const std::array eye{
        LathePoint{0.55f * radius, half - 0.03f}, LathePoint{0.36f * radius, half}, LathePoint{0.0f, half + 0.012f}};
    draft.addSmoothLathe(middle, AHEAD, eye, segments, own(0x202428));
    if (aircraft.m_detail.m_isFar) {
        return;
    }
    if (aircraft.m_detail.m_hasMarks) {
        for (const auto& [along, colour] : {std::pair{0.22f, 0x8A6A2AU}, std::pair{-0.10f, 0xC9A227U}}) {
            const std::array band{
                LathePoint{1.02f * radius, along * length - 0.022f},
                LathePoint{1.02f * radius, along * length + 0.022f}};
            draft.addLathe(middle, AHEAD, band, segments, own(colour));
        }
    }
    for (std::size_t fin = 0; fin < 4; ++fin) {
        const float turn = TURN * (static_cast<float>(fin) + 0.5f) / 4.0f;
        const Vec3 out{std::cos(turn), std::sin(turn), 0.0f};
        const auto addFin = [&](float front, float chord, float span, float swept, float tip) {
            const Vec3 root = middle + out * (0.8f * radius) + AHEAD * front;
            const Wing blade(
                {{.m_front = root, .m_chord = chord, .m_thick = 0.03f},
                 {.m_front = root + out * span - AHEAD * swept, .m_chord = tip, .m_thick = 0.03f}});
            blade.addTo(draft, {.m_along = 1, .m_around = 2, .m_upper = STORE_GREY, .m_lower = STORE_GREY});
        };
        addFin(-half + 0.46f, 0.44f, 0.24f, 0.22f, 0.22f);
        addFin(half - 0.34f, 0.17f, 0.14f, 0.13f, 0.04f);
    }
}

void addRail(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& middle, float length) {
    const std::array cuts{
        PodCut{middle - AHEAD * (0.5f * length), 0.024f, 0.026f, 0.026f, 3.0f},
        PodCut{middle - AHEAD * (0.36f * length), 0.045f, 0.052f, 0.052f, 3.6f},
        PodCut{middle + AHEAD * (0.36f * length), 0.045f, 0.052f, 0.052f, 3.6f},
        PodCut{middle + AHEAD * (0.5f * length), 0.012f, 0.016f, 0.016f, 2.4f}};
    Pod(cuts, 0.01f)
        .addTo(
            draft, {.m_along = aircraft.pieces(8, 3), .m_around = aircraft.pieces(12, 4), .m_dress = {Finish::PAINT}});
}

void addHook(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& front, const Vec3& rear, bool isStriped) {
    const std::size_t sides = aircraft.pieces(8, 3);
    const std::size_t bands = isStriped && aircraft.m_detail.m_hasMarks ? 9 : 1;
    for (std::size_t band = 0; band < bands; ++band) {
        const auto at = [&](std::size_t index) {
            return front + (rear - front) * (static_cast<float>(index) / static_cast<float>(bands));
        };
        const Dress dress = band % 2 == 0 ? own(0xE4E5E3) : BLADE_BLACK;
        addRod(draft, at(band), at(band + 1), {0.035f, 0.035f}, sides, isStriped ? dress : LEG_PAINT);
    }
    draft.addBox(
        rear - UP * 0.02f, {0.055f, 0.045f, 0.075f}, 0.015f, aircraft.m_detail.m_edgeSteps, metal(Metal::STEEL));
}

void addFighterFuselage(AircraftDraft& aircraft, float radome, float rear) {
    const Fuselage& fuselage = aircraft.m_plan.m_fuselage;
    MeshDraft& body = aircraft[Part::BODY];
    const std::size_t around = aircraft.pieces(44, 8);
    Cockpit cockpit(aircraft, *aircraft.m_plan.m_canopy);
    cockpit.addFuselage(
        body, aircraft.along(rear), aircraft.along(radome), aircraft.pieces(48, 10), around, SMALL_SHEETS);
    fuselage.addTo(
        body,
        {.m_first = aircraft.along(radome),
         .m_last = fuselage.lines().m_nose.m_along,
         .m_along = aircraft.pieces(14, 4),
         .m_around = around,
         .m_dress = {Finish::CALIPER}});
    if (aircraft.m_detail.m_hasMarks) {
        fuselage.addTo(
            body,
            {.m_first = aircraft.along(radome) - 0.010f,
             .m_last = aircraft.along(radome) + 0.006f,
             .m_along = 1,
             .m_around = around,
             .m_dress = own(0x33373B),
             .m_proud = 0.002f});
    }
    cockpit.addGlass(SMALL_SHEETS);
    cockpit.addRoom();
}

}  // namespace MakersDozen::Vehicles
