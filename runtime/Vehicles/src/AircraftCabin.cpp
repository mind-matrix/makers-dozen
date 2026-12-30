#include "AircraftCabin.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Seat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How far a pane reaches behind the edge of its opening, and how far behind the skin it is.
constexpr float PANE_LAP = 0.012f;
constexpr float PANE_DEPTH = 0.006f;
constexpr Dress FLOOR = own(0x3B3E42);
constexpr Dress SEAL = own(0x202224);
constexpr Dress CONSOLE = own(0x2A2D30);

CutoutMesh
skinMesh(const AircraftDraft& aircraft, const Fuselage& fuselage, Dress outside, Dress inside, float thickness) {
    CutoutMesh mesh = cutoutMesh(aircraft.m_detail, outside, thickness, 0.004f);
    mesh.m_cell = cellOn(fuselage, mesh.m_cell);
    mesh.m_inside = inside;
    return mesh;
}

void addGlass(AircraftDraft& aircraft, MeshDraft& panes, const Fuselage& fuselage, const Outline& outline) {
    CutoutMesh mesh = cutoutMesh(aircraft.m_detail, {Finish::GLASS}, 0.0f, 0.0f);
    mesh.m_cell = cellOn(fuselage, mesh.m_cell);
    mesh.m_hasBack = false;
    addCutout(panes, drawnIn(outline, -PANE_LAP), {}, mesh, fuselage.laying(-PANE_DEPTH));
}

/// The left half of the skin with its openings, the panes and the left doors.
void addLeftSide(AircraftDraft& aircraft, const Fuselage& fuselage, const CabinPlan& plan) {
    MeshDraft skin;
    MeshDraft panes;
    std::vector<Outline> holes = plan.m_panes;
    for (const DoorPlan& door : aircraft.m_plan.m_doors) {
        holes.push_back(door.m_outline);
    }
    addCutout(
        skin, plan.m_skin, holes, skinMesh(aircraft, fuselage, plan.m_dress, plan.m_inside, 0.035f), fuselage.laying());
    for (const Outline& pane : plan.m_panes) {
        addGlass(aircraft, panes, fuselage, pane);
    }
    if (!plan.m_windscreen.empty()) {
        CutoutMesh mesh = cutoutMesh(aircraft.m_detail, {Finish::GLASS}, 0.0f, 0.0f);
        mesh.m_cell = cellOn(fuselage, mesh.m_cell);
        mesh.m_hasBack = false;
        addCutout(panes, plan.m_windscreen, {}, mesh, fuselage.laying(-PANE_DEPTH));
    }
    aircraft[Part::BODY].append(skin);
    aircraft[Part::BODY].appendMirrored(skin);
    aircraft.glass(Part::BODY).append(panes);
    aircraft.glass(Part::BODY).appendMirrored(panes);
}

void addDoor(AircraftDraft& aircraft, const Fuselage& fuselage, const CabinPlan& plan, const DoorPlan& door) {
    MeshDraft leaf;
    MeshDraft panes;
    const CutoutMesh mesh = skinMesh(aircraft, fuselage, plan.m_dress, plan.m_inside, 0.030f);
    addCutout(leaf, drawnIn(door.m_outline, 0.007f), door.m_windows, mesh, fuselage.laying(0.003f));
    for (const Outline& window : door.m_windows) {
        addGlass(aircraft, panes, fuselage, window);
        if (aircraft.m_detail.m_hasMarks) {
            addJoint(aircraft, leaf, fuselage, drawnIn(window, -0.022f), 0.018f, 0.005f);
        }
    }
    if (aircraft.m_detail.m_hasMarks) {
        const bool isSliding = length(door.m_slide) > 0.0f;
        const float ahead = std::lerp(door.m_outline[0].m_along, door.m_outline[1].m_along, isSliding ? 0.90f : 0.12f);
        const float up = std::lerp(door.m_outline[0].m_up, door.m_outline[3].m_up, 0.38f);
        const SheetPoint face = fuselage.faceAt(up / fuselage.girth(), ahead);
        const Vec3 at = face.m_position + face.m_normal * 0.022f;
        leaf.addBox(at, {0.010f, 0.014f, 0.055f}, 0.006f, 1, metal(Metal::ALUMINIUM));
        leaf.addBox(
            at - face.m_normal * 0.012f + AHEAD * 0.040f, {0.014f, 0.014f, 0.012f}, 0.0f, 0, metal(Metal::ALUMINIUM));
    }
    aircraft[door.m_part].append(leaf);
    aircraft.glass(door.m_part).append(panes);
    if (door.m_isPair) {
        const Part right = rightOf(door.m_part);
        aircraft[right].appendMirrored(leaf);
        aircraft.glass(right).appendMirrored(panes);
    }
}

/// The floor and the wall behind the room, and the rail that a door slides on.
void addRoom(AircraftDraft& aircraft, const Fuselage& fuselage, const CabinPlan& plan) {
    MeshDraft& body = aircraft[Part::BODY];
    std::vector<Vec3> left;
    std::vector<Vec3> right;
    for (const float along : evenly(plan.m_rear, plan.m_front, aircraft.pieces(16, 5))) {
        const Vec3 edge = fuselage.at(fuselage.aroundAt(along, plan.m_floor), along);
        left.push_back({0.985f * edge.x, plan.m_floor, along});
        right.push_back({-0.985f * edge.x, plan.m_floor, along});
    }
    body.addStrip(left, right, UP, FLOOR, 0.75f);
    std::vector<Vec3> ring;
    for (const float around : evenly(-0.25f, 0.75f, aircraft.pieces(36, 8))) {
        const SheetPoint face = fuselage.faceAt(around, plan.m_rear);
        ring.push_back(face.m_position - face.m_normal * 0.02f);
    }
    const Vec3 middle{0.0f, fuselage.lines().m_waist.at(plan.m_rear), plan.m_rear};
    body.addStrip(ring, std::vector<Vec3>(ring.size(), middle), AHEAD, plan.m_inside, 0.7f);
    if (!aircraft.m_detail.m_hasMarks) {
        return;
    }
    for (const DoorPlan& door : aircraft.m_plan.m_doors) {
        if (length(door.m_slide) == 0.0f) {
            continue;
        }
        const float front = door.m_outline[1].m_along;
        const float rear = door.m_outline[0].m_along + door.m_slide.z;
        addBothSides(body, [&](MeshDraft& side) {
            for (const float up : {door.m_outline[0].m_up - 0.035f, door.m_outline[3].m_up + 0.035f}) {
                std::vector<Vec3> rail;
                for (const float along : evenly(rear, front, 10)) {
                    const SheetPoint face = fuselage.faceAt(up / fuselage.girth(), along);
                    rail.push_back(face.m_position + face.m_normal * 0.006f);
                }
                side.addTube(rail, 0.011f, 6, SEAL);
            }
        });
    }
}

}  // namespace

void addCabin(AircraftDraft& aircraft, const Fuselage& fuselage, const CabinPlan& plan) {
    if (aircraft.m_detail.m_hasInterior) {
        addLeftSide(aircraft, fuselage, plan);
        for (const DoorPlan& door : aircraft.m_plan.m_doors) {
            addDoor(aircraft, fuselage, plan, door);
        }
        addRoom(aircraft, fuselage, plan);
        return;
    }
    MeshDraft& body = aircraft[Part::BODY];
    fuselage.addTo(
        body,
        {.m_first = plan.m_skin.front().m_along,
         .m_last = plan.m_skin[1].m_along,
         .m_along = aircraft.pieces(20, 4),
         .m_around = aircraft.piecesAround(),
         .m_dress = plan.m_dress});
    std::vector<Outline> panes = plan.m_panes;
    if (!plan.m_windscreen.empty()) {
        panes.push_back(plan.m_windscreen);
    }
    for (const DoorPlan& door : aircraft.m_plan.m_doors) {
        panes.insert(panes.end(), door.m_windows.begin(), door.m_windows.end());
    }
    addBothSides(body, [&](MeshDraft& side) {
        for (const Outline& pane : panes) {
            addPatch(aircraft, side, fuselage, pane, {Finish::DARK_GLASS}, 0.006f);
        }
    });
}

void addCabinSeat(AircraftDraft& aircraft, const SeatPlan& plan) {
    MeshDraft& body = aircraft[Part::BODY];
    addSeat(body, plan, aircraft.m_detail);
    body.addBox(
        plan.m_hips + Vec3{0.0f, -0.145f, 0.05f},
        {0.985f * plan.m_halfWide, 0.012f, 0.19f},
        0.0f,
        aircraft.m_detail.m_edgeSteps,
        {Finish::TRIM},
        {},
        0.5f);
}

void addFlightDeck(AircraftDraft& aircraft, const FlightDeck& deck) {
    MeshDraft& body = aircraft[Part::BODY];
    const ShapeDetail& detail = aircraft.m_detail;
    const Vec3& board = deck.m_board;
    addBoard(
        aircraft,
        body,
        {.m_middle = board,
         .m_halfWide = deck.m_halfWide,
         .m_halfHigh = deck.m_halfHigh,
         .m_lean = 0.12f,
         .m_screens = deck.m_screens,
         .m_hood = 0.14f});
    const float under = board.y - deck.m_halfHigh;
    body.addBox(
        {0.0f, 0.5f * (deck.m_floor + under), board.z - 0.02f},
        {0.15f, 0.5f * (under - deck.m_floor) + 0.02f, 0.10f},
        0.015f,
        detail.m_edgeSteps,
        CONSOLE);
    const Vec3& pilot = aircraft.m_plan.m_pilot;
    const float reach = board.z - pilot.z;
    body.addBox(
        {0.0f, deck.m_floor + 0.17f, pilot.z + 0.42f * reach},
        {0.13f, 0.18f, 0.44f * reach},
        0.02f,
        detail.m_edgeSteps,
        CONSOLE);
    for (const Vec3& hips : {aircraft.m_plan.m_pilot, aircraft.m_plan.m_passenger}) {
        addCabinSeat(aircraft, {.m_hips = hips, .m_halfWide = 0.235f, .m_lean = 0.20f, .m_floor = deck.m_floor});
        if (!detail.m_hasMarks) {
            continue;
        }
        const Vec3 foot{hips.x, deck.m_floor, hips.z + 0.46f};
        addStick(aircraft, body, foot, {hips.x, hips.y + 0.16f, hips.z + 0.40f});
        addPedals(aircraft, body, {hips.x, deck.m_floor + 0.10f, board.z - 0.10f});
        if (deck.m_hasLevers) {
            const Vec3 hinge{hips.x + 0.29f, deck.m_floor + 0.14f, hips.z - 0.10f};
            addRod(
                body, hinge, hinge + Vec3{0.0f, 0.20f, 0.46f}, {0.015f, 0.018f}, aircraft.pieces(8, 4), {Finish::TRIM});
            addRod(
                body,
                hinge + LEFT * -0.05f,
                hinge + LEFT * 0.05f,
                {0.03f, 0.03f},
                aircraft.pieces(8, 4),
                {Finish::TRIM});
            body.addBox(
                {hinge.x, deck.m_floor + 0.07f, hinge.z}, {0.035f, 0.075f, 0.06f}, 0.01f, detail.m_edgeSteps, CONSOLE);
        }
    }
    if (detail.m_hasTrifles) {
        for (const float side : {-1.0f, 1.0f}) {
            for (const float along : evenly(0.15f, 0.75f, 3)) {
                body.addBox(
                    {0.055f * side, deck.m_floor + 0.355f, pilot.z + along * reach},
                    {0.045f, 0.006f, 0.055f},
                    0.0f,
                    0,
                    {Finish::SCREEN, 0});
            }
        }
    }
}

}  // namespace MakersDozen::Vehicles
