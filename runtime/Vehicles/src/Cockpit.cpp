#include "Cockpit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float PI = std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float STEP = 0.004f;
constexpr Dress ROOM_GREY = own(0x5A6066);
constexpr Dress SEAT_BLACK = own(0x26282B);
constexpr Dress SEAT_GREEN = own(0x4C5440);

}  // namespace

Cockpit::Cockpit(AircraftDraft& aircraft, const CanopyPlan& canopy) :
        m_aircraft(aircraft), m_fuselage(aircraft.m_plan.m_fuselage), m_canopy(canopy) {
}

float Cockpit::edgeAt(float along) const {
    const float middle = 0.5f * (m_canopy.m_rear + m_canopy.m_front);
    const float half = 0.5f * (m_canopy.m_front - m_canopy.m_rear);
    const float share = std::clamp((along - middle) / half, -1.0f, 1.0f);
    const float round = std::pow(std::max(1.0f - std::pow(std::abs(share), 2.3f), 0.0f), 0.62f);
    return m_fuselage.aroundAside(along, m_canopy.m_halfWide * round * (1.0f - 0.10f * share));
}

Vec3 Cockpit::pointAt(float across, float along) const {
    const Vec3 edge = m_fuselage.at(edgeAt(along), along);
    const float share = (along - m_canopy.m_rear) / (m_canopy.m_front - m_canopy.m_rear);
    const float peak = m_canopy.m_highest;
    const float away = share > peak ? (share - peak) / (1.0f - peak) : (peak - share) / peak;
    const float round =
        std::pow(std::max(1.0f - std::pow(std::min(away, 1.0f), share > peak ? 1.75f : 1.9f), 0.0f), 0.9f);
    const float top = std::max(m_fuselage.at(0.25f, along).y - edge.y, 0.0f) + 0.012f;
    const float rise = std::max(m_canopy.m_rise * round, top);
    const float angle = PI * across;
    return {edge.x * std::cos(angle), edge.y + rise * std::pow(std::max(std::sin(angle), 0.0f), 0.88f), along};
}

SheetPoint Cockpit::glassAt(float across, float along, float proud) const {
    const float before = std::clamp(across - STEP, 0.0f, 1.0f);
    const float beyond = std::clamp(across + STEP, 0.0f, 1.0f);
    const float behind = std::max(along - STEP, m_canopy.m_rear);
    const float ahead = std::min(along + STEP, m_canopy.m_front);
    const Vec3 around = pointAt(beyond, along) - pointAt(before, along);
    const Vec3 way = pointAt(across, ahead) - pointAt(across, behind);
    const Vec3 facing = cross(around, way);
    const float size = length(facing);
    SheetPoint point{pointAt(across, along), size > 1.0e-9f ? facing / size : UP, {along, across}};
    point.m_position += point.m_normal * proud;
    return point;
}

void Cockpit::addFuselage(
    MeshDraft& draft,
    float rear,
    float front,
    std::size_t along,
    std::size_t around,
    Dress dress) {
    if (!m_aircraft.m_detail.m_hasInterior) {
        m_fuselage.addTo(
            draft, {.m_first = rear, .m_last = front, .m_along = along, .m_around = around, .m_dress = dress});
        return;
    }
    const auto addPiece = [&](float first, float last, std::size_t rows) {
        const bool isOpen = first >= m_canopy.m_rear - 1.0e-4f && last <= m_canopy.m_front + 1.0e-4f;
        if (last - first < 1.0e-3f) {
            return;
        }
        std::vector<float> places = evenly(first, last, std::max<std::size_t>(rows, 1));
        if (isOpen) {
            for (float& place : places) {
                const float share = (place - first) / (last - first);
                place = std::lerp(first, last, 0.5f - 0.5f * std::cos(PI * share));
            }
        }
        addBothSides(draft, [&](MeshDraft& side) {
            side.add(
                Sheet{
                    evenly(0.0f, 1.0f, std::max<std::size_t>(around / 2, 3)),
                    places,
                    [&](float share, float at) {
                        return m_fuselage.faceAt(std::lerp(-0.25f, isOpen ? edgeAt(at) : 0.25f, share), at);
                    }},
                dress);
        });
    };
    const float reach = front - rear;
    const auto rowsOf = [&](float length) {
        return static_cast<std::size_t>(std::lround(static_cast<float>(along) * length / reach));
    };
    addPiece(rear, m_canopy.m_rear, rowsOf(m_canopy.m_rear - rear));
    const float length = m_canopy.m_front - m_canopy.m_rear;
    addPiece(m_canopy.m_rear, m_canopy.m_front, std::max<std::size_t>(rowsOf(length), m_aircraft.pieces(22, 8)));
    addPiece(m_canopy.m_front, front, rowsOf(front - m_canopy.m_front));
}

void Cockpit::addPane(MeshDraft& draft, float rear, float front, std::size_t along) {
    std::vector<float> places;
    const float length = m_canopy.m_front - m_canopy.m_rear;
    for (const float share : evenly(0.0f, 1.0f, along)) {
        const float place = m_canopy.m_rear + length * (0.5f - 0.5f * std::cos(PI * share));
        if (place > rear + 0.01f * length && place < front - 0.01f * length) {
            places.push_back(place);
        }
    }
    places.insert(places.begin(), rear);
    places.push_back(front);
    draft.add(
        Sheet{
            evenly(0.0f, 1.0f, m_aircraft.pieces(20, 5)),
            places,
            [&](float across, float at) { return glassAt(across, at); }},
        {Finish::GLASS});
}

void Cockpit::addBow(MeshDraft& draft, float along, float wide, Dress frame, float proud) {
    const float first = std::max(along - wide, m_canopy.m_rear);
    const float last = std::min(along + wide, m_canopy.m_front);
    const Sheet bow{evenly(0.0f, 1.0f, m_aircraft.pieces(20, 5)), std::array{first, last}, [&](float across, float at) {
                        return glassAt(across, at, proud);
                    }};
    draft.add(bow, frame);
    Sheet inner = bow.turned();
    inner.lift(2.0f * proud + 0.004f);
    draft.add(inner, SEAT_BLACK);
}

void Cockpit::addSill(MeshDraft& draft, float rear, float front, Dress frame) {
    const std::size_t along = m_aircraft.pieces(24, 6);
    for (const bool isLeft : {true, false}) {
        const float edge = isLeft ? 0.0f : 1.0f;
        const float inner = isLeft ? 0.035f : 0.965f;
        std::array<float, 2> across{std::min(edge, inner), std::max(edge, inner)};
        const Sheet strip{
            across, evenly(rear, front, along), [&](float share, float at) { return glassAt(share, at, 0.005f); }};
        draft.add(strip, frame);
        Sheet back = strip.turned();
        back.lift(0.014f);
        draft.add(back, SEAT_BLACK);
    }
}

void Cockpit::addGlass(Dress frame) {
    const std::size_t along = m_aircraft.pieces(30, 8);
    const bool isInOne = m_canopy.m_last >= m_canopy.m_front;
    PartDraft& lid = m_aircraft.m_parts[Part::CANOPY];
    PartDraft& body = m_aircraft.m_parts[Part::BODY];
    addPane(lid.m_glass, m_canopy.m_first, m_canopy.m_last, along);
    if (m_canopy.m_first > m_canopy.m_rear + 0.02f) {
        addPane(body.m_glass, m_canopy.m_rear, m_canopy.m_first, along);
    }
    if (!isInOne) {
        addPane(body.m_glass, m_canopy.m_last, m_canopy.m_front, along);
    }
    if (m_aircraft.m_detail.m_isFar) {
        return;
    }
    addBow(lid.m_solid, m_canopy.m_first + 0.035f, 0.030f, frame, 0.006f);
    addSill(lid.m_solid, m_canopy.m_first, m_canopy.m_last - (isInOne ? 0.02f : 0.0f), frame);
    if (!isInOne) {
        addBow(lid.m_solid, m_canopy.m_last - 0.030f, 0.026f, frame, 0.006f);
        addBow(body.m_solid, m_canopy.m_last + 0.026f, 0.022f, frame, 0.005f);
        addSill(body.m_solid, m_canopy.m_last, m_canopy.m_front - 0.02f, frame);
    }
}

void Cockpit::addSeat(MeshDraft& draft, const Vec3& hips) {
    const std::size_t steps = m_aircraft.m_detail.m_edgeSteps;
    const Quat lean = Quat::fromAxisAngle(LEFT, -0.32f);
    const Seating back{hips + Vec3{0.0f, 0.28f, -0.24f}, lean};
    draft.addBox(back.at({0.0f, 0.0f, -0.09f}), {0.23f, 0.52f, 0.06f}, 0.015f, steps, SEAT_BLACK, lean);
    draft.addBox(back.at({0.0f, -0.06f, 0.0f}), {0.19f, 0.30f, 0.045f}, 0.035f, steps, SEAT_GREEN, lean);
    draft.addBox(back.at({0.0f, 0.44f, 0.0f}), {0.15f, 0.12f, 0.07f}, 0.030f, steps, SEAT_BLACK, lean);
    draft.addBox(hips + Vec3{0.0f, -0.17f, 0.02f}, {0.22f, 0.065f, 0.24f}, 0.030f, steps, SEAT_GREEN);
    const float under = hips.y - 0.21f;
    const float half = std::max(0.5f * (under - m_aircraft.m_plan.m_floor), 0.14f);
    draft.addBox({hips.x, under - half, hips.z}, {0.23f, half, 0.23f}, 0.015f, steps, SEAT_BLACK);
    if (!m_aircraft.m_detail.m_hasMarks) {
        return;
    }
    for (const float side : {-1.0f, 1.0f}) {
        draft.addBox(back.at({0.23f * side, 0.0f, -0.02f}), {0.012f, 0.40f, 0.05f}, 0.0f, 0, ROOM_GREY, lean);
        const std::vector<Vec3> strap = smoothLine(
            {back.at({0.05f * side, 0.36f, 0.02f}),
             back.at({0.08f * side, 0.12f, 0.055f}),
             back.at({0.10f * side, -0.24f, 0.055f})},
            4);
        draft.addTube(strap, 0.016f, 4, own(0x7A7460));
        const std::vector<Vec3> loop = smoothLine(
            {hips + Vec3{0.02f * side, -0.12f, 0.27f},
             hips + Vec3{0.05f * side, -0.05f, 0.285f},
             hips + Vec3{0.0f, -0.02f, 0.285f}},
            4);
        draft.addTube(loop, 0.012f, 5, WARNING_YELLOW);
        const std::vector<Vec3> face = smoothLine(
            {back.at({0.03f * side, 0.58f, 0.02f}),
             back.at({0.05f * side, 0.62f, 0.09f}),
             back.at({0.0f, 0.60f, 0.11f})},
            4);
        draft.addTube(face, 0.012f, 5, WARNING_YELLOW);
    }
}

void Cockpit::addRoom() {
    if (!m_aircraft.m_detail.m_hasInterior) {
        return;
    }
    MeshDraft& draft = m_aircraft[Part::BODY];
    const float floor = m_aircraft.m_plan.m_floor;
    const auto wallAt = [&](float depth, float along) {
        const Vec3 edge = m_fuselage.at(edgeAt(along), along);
        const Vec3 foot{0.80f * edge.x, std::min(floor, edge.y - 0.02f), along};
        return edge + (foot - edge) * depth;
    };
    const std::size_t rows = m_aircraft.pieces(22, 8);
    std::vector<float> places;
    for (const float share : evenly(0.0f, 1.0f, rows)) {
        places.push_back(std::lerp(m_canopy.m_rear, m_canopy.m_front, 0.5f - 0.5f * std::cos(PI * share)));
    }
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 across{side, 1.0f, 1.0f};
        std::vector<Vec3> high;
        std::vector<Vec3> low;
        std::vector<Vec3> middle;
        for (const float place : places) {
            high.push_back(wallAt(0.0f, place) * across);
            low.push_back(wallAt(1.0f, place) * across);
            middle.push_back({0.0f, low.back().y, place});
        }
        draft.addStrip(high, low, -LEFT * side, ROOM_GREY, 0.7f);
        draft.addStrip(low, middle, UP, ROOM_GREY, 0.45f);
    }
    const bool isForTwo = m_aircraft.m_recipe.m_crew == Crew::TWO;
    const AircraftPlan& plan = m_aircraft.m_plan;
    for (const Vec3& hips : isForTwo ? std::vector{plan.m_pilot, plan.m_passenger} : std::vector{plan.m_pilot}) {
        addSeat(draft, hips);
        const float ahead = hips.z + 0.86f;
        const Vec3 edge = m_fuselage.at(edgeAt(ahead), ahead);
        const float wide = std::max(0.88f * edge.x, 0.16f);
        addBoard(
            m_aircraft,
            draft,
            {.m_middle = {0.0f, edge.y - 0.10f, ahead},
             .m_halfWide = wide,
             .m_halfHigh = 0.17f,
             .m_lean = 0.18f,
             .m_screens = 3,
             .m_hood = 0.16f});
        for (const float side : {-1.0f, 1.0f}) {
            const float beside = hips.z + 0.30f;
            const float wall = m_fuselage.at(edgeAt(beside), beside).x;
            draft.addBox(
                {side * (0.86f * wall - 0.05f), hips.y - 0.02f, beside},
                {0.06f, 0.05f, 0.42f},
                0.012f,
                m_aircraft.m_detail.m_edgeSteps,
                SEAT_BLACK);
        }
        if (m_aircraft.m_detail.m_hasMarks) {
            addStick(m_aircraft, draft, {0.0f, floor, hips.z + 0.44f}, {0.0f, hips.y + 0.10f, hips.z + 0.40f});
            const Vec3 screen{0.0f, edge.y + 0.12f, ahead + 0.10f};
            for (const float side : {-1.0f, 1.0f}) {
                addRod(
                    draft,
                    screen + Vec3{0.085f * side, -0.12f, 0.0f},
                    screen + Vec3{0.085f * side, 0.06f, 0.0f},
                    {0.008f, 0.008f},
                    4,
                    SEAT_BLACK);
            }
            draft.addBox(screen - UP * 0.10f, {0.095f, 0.045f, 0.07f}, 0.01f, 1, SEAT_BLACK);
            Vehicles::addPane(
                m_aircraft.glass(Part::BODY), {screen, Quat::fromAxisAngle(LEFT, 0.5f)}, 0.08f, 0.07f, {Finish::GLASS});
        }
    }
}

}  // namespace MakersDozen::Vehicles
