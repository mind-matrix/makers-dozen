#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "AircraftBodies.h"
#include "FuselageDress.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float WINDOW_PITCH = 0.79f;
constexpr Dress WING_GREY = largeSheets(0xC4C8CB);
/// The black rubber on leading edges that sheds ice.
constexpr float BOOT_WIDTH = 0.07f;

/// Builds an airliner with a propeller at each of its high wings.
class RegionalAirliner final {
public:
    explicit RegionalAirliner(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        addFuselage();
        addSaddle();
        addWings();
        addTail();
        addNacelles();
        addFrontLeg();
        addWindows();
        if (m_isNear) {
            addDoors();
            addFittings();
            addLights();
        }
    }

private:
    void addFuselage() {
        const FuselageLines& lines = m_fuselage.lines();
        const float front = m_aircraft.along(4.6f);
        FuselageMesh mesh{
            .m_first = lines.m_tail.m_along,
            .m_last = front,
            .m_along = m_aircraft.pieces(28, 5),
            .m_around = m_aircraft.pieces(48, 9),
            .m_dress = LARGE_SHEETS};
        m_fuselage.addTo(m_body, mesh);
        mesh.m_first = front;
        mesh.m_last = lines.m_nose.m_along;
        mesh.m_along = m_aircraft.pieces(22, 5);
        m_fuselage.addTo(m_body, mesh);
    }

    /// What joins the wing to the top of the fuselage.
    void addSaddle() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const float wide = m_plan.m_wide;
        const Fuselage saddle(
            {.m_halfWidth =
                 {{along(17.4f), 0.35f * wide},
                  {along(15.6f), 0.78f * wide},
                  {along(13.0f), 0.98f * wide},
                  {along(10.8f), 0.80f * wide},
                  {along(9.4f), 0.35f * wide}},
             .m_top =
                 {{along(17.4f), 3.74f + lift},
                  {along(15.4f), 4.02f + lift},
                  {along(13.0f), 4.30f + lift},
                  {along(11.2f), 4.24f + lift},
                  {along(9.4f), 3.76f + lift}},
             .m_waist = {{along(13.0f), 3.40f + lift}},
             .m_foot = {{along(13.0f), 3.0f + lift}},
             .m_upper = {{0.0f, 2.8f}},
             .m_tail = {along(17.4f), 3.64f + lift, 1.4f},
             .m_nose = {along(9.4f), 3.60f + lift, 1.4f}});
        const float middle = along(13.0f);
        FuselageMesh mesh{
            .m_first = along(17.4f),
            .m_last = middle,
            .m_from = -0.02f,
            .m_to = 0.52f,
            .m_along = m_aircraft.pieces(12, 3),
            .m_around = m_aircraft.pieces(20, 5),
            .m_dress = LARGE_SHEETS};
        saddle.addTo(m_body, mesh);
        mesh.m_first = middle;
        mesh.m_last = along(9.4f);
        saddle.addTo(m_body, mesh);
    }

    void addWings() {
        addWing(
            m_aircraft,
            *m_plan.m_wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = WING_GREY,
             .m_lower = WING_GREY,
             .m_flapDress = WING_GREY,
             .m_along = 20,
             .m_around = 11,
             .m_edge = BLADE_BLACK,
             .m_edgeWidth = BOOT_WIDTH},
            true);
    }

    void addTail() {
        addWing(
            m_aircraft,
            m_plan.m_tailplane,
            {.m_part = Part::TAIL,
             .m_flaps = {m_plan.m_elevator},
             .m_upper = WING_GREY,
             .m_lower = WING_GREY,
             .m_flapDress = WING_GREY,
             .m_along = 8,
             .m_edge = BLADE_BLACK,
             .m_edgeWidth = BOOT_WIDTH},
            true);
        addWing(
            m_aircraft,
            m_plan.m_fin,
            {.m_part = Part::TAIL,
             .m_flaps = {m_plan.m_rudder},
             .m_upper = LARGE_SHEETS,
             .m_lower = LARGE_SHEETS,
             .m_flapDress = LARGE_SHEETS,
             .m_along = 12,
             .m_edge = BLADE_BLACK,
             .m_edgeWidth = 0.6f * BOOT_WIDTH},
            false);
        MeshDraft& tail = m_aircraft[Part::TAIL];
        const Vec3 top = m_plan.m_tailplane.middleAt(0.0f, 0.0f);
        const float chord = m_plan.m_tailplane.chordAt(0.0f);
        const std::array bullet{
            PodCut{top - AHEAD * (1.14f * chord), 0.02f, 0.02f, 0.02f},
            PodCut{top - AHEAD * (0.80f * chord), 0.15f, 0.15f, 0.15f},
            PodCut{top - AHEAD * (0.25f * chord), 0.21f, 0.21f, 0.21f},
            PodCut{top + AHEAD * 0.18f, 0.12f, 0.12f, 0.12f},
            PodCut{top + AHEAD * 0.42f, 0.02f, 0.02f, 0.02f}};
        Pod(bullet, 0.03f)
            .addTo(
                tail,
                {.m_along = m_aircraft.pieces(14, 4),
                 .m_around = m_aircraft.pieces(16, 5),
                 .m_dress = {Finish::PAINT}});
        addFinRoot(tail);
    }

    /// The long low fin ahead of the fin.
    void addFinRoot(MeshDraft& tail) {
        const float top = m_plan.m_fuselage.lines().m_top.at(m_aircraft.along(19.0f));
        const Vec3 join = m_plan.m_fin.middleAt(m_plan.m_fin.shareOf(1), 0.0f);
        const Wing root(
            {{.m_front = {0.0f, top - 0.10f, m_aircraft.along(18.4f)}, .m_chord = 6.4f, .m_thick = 0.030f},
             {.m_front = {0.0f, top + 0.22f, m_aircraft.along(20.6f)}, .m_chord = 4.6f, .m_thick = 0.040f},
             {.m_front = {0.0f, join.y + 0.10f, join.z + 0.02f}, .m_chord = 1.6f, .m_thick = 0.070f}});
        root.addTo(
            tail,
            {.m_along = m_aircraft.pieces(6, 2),
             .m_around = m_aircraft.pieces(8, 2),
             .m_upper = LARGE_SHEETS,
             .m_lower = LARGE_SHEETS,
             .m_closesLast = false});
    }

    [[nodiscard]] Pod nacelle() const {
        const float x = m_plan.m_engine.x;
        const auto cut = [&](float station, float wide, float top, float foot) {
            const float middle = 0.5f * (top + foot);
            const float half = 0.5f * (top - foot);
            return PodCut{m_aircraft.at(x, middle, station), wide, half, half, 2.7f};
        };
        const std::array cuts{
            cut(18.05f, 0.08f, 3.82f, 3.66f),
            cut(17.30f, 0.32f, 4.00f, 3.12f),
            cut(16.40f, 0.48f, 4.08f, 2.80f),
            cut(14.80f, 0.54f, 4.10f, 2.70f),
            cut(12.60f, 0.56f, 4.16f, 2.68f),
            cut(11.10f, 0.55f, 4.14f, 2.72f),
            cut(10.10f, 0.49f, 4.02f, 2.80f),
            cut(9.45f, 0.40f, 3.90f, 3.00f),
            cut(9.20f, 0.33f, 3.84f, 3.18f)};
        return Pod(cuts, 0.02f);
    }

    void addNacelles() {
        const Pod pod = nacelle();
        MeshDraft left;
        pod.addTo(
            left,
            {.m_along = m_aircraft.pieces(26, 6), .m_around = m_aircraft.pieces(24, 7), .m_dress = {Finish::CALIPER}});
        const Vec3& hub = m_plan.m_engine;
        const float size = m_plan.m_frame.m_aircraft.m_propellerRadius;
        const std::array spinner{
            LathePoint{0.330f, -0.12f},
            LathePoint{0.335f, 0.02f},
            LathePoint{0.29f, 0.20f},
            LathePoint{0.18f, 0.38f},
            LathePoint{0.0f, 0.48f}};
        const std::size_t segments = m_aircraft.pieces(28, 7);
        left.addSmoothLathe(hub, AHEAD, spinner, segments, BLADE_BLACK);
        if (!m_aircraft.m_detail.m_isFar) {
            pod.addPatch(left, {0.75f, 0.945f, 0.13f, 0.030f, 2.6f}, segments, 0.004f, DARK_ROOM);
            for (const float around : {0.03f, 0.47f}) {
                pod.addPatch(left, {around, 0.42f, 0.055f, 0.055f, 2.4f}, segments, 0.006f, metal(Metal::SCORCHED));
                pod.addPatch(left, {around, 0.42f, 0.040f, 0.040f, 2.4f}, segments, 0.010f, DARK_ROOM);
            }
        }
        const PodPatch bay{0.75f, 0.425f, 0.105f, 0.195f, 7.0f};
        pod.addPatch(left, bay, segments, 0.006f, DARK_ROOM);

        const GearLeg& leg = m_plan.m_mainLeg;
        MeshDraft lid;
        pod.addPatch(lid, bay, segments, 0.022f, {Finish::CALIPER});
        unfold(lid, leg);
        MeshDraft gear;
        gear.append(lid);
        gear.append(turnedOver(lid, BAY_PAINT));
        addLeg(m_aircraft, gear, leg, {.m_reach = {0.30f, 0.30f}, .m_braceAt = 0.40f});
        for (const float side : {-1.0f, 1.0f}) {
            addRod(
                gear,
                leg.m_hinge + LEFT * (0.26f * side),
                leg.m_hinge + (leg.m_axle - leg.m_hinge) * 0.30f,
                {0.045f, 0.045f},
                m_aircraft.pieces(8, 3),
                LEG_PAINT);
        }
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
        m_aircraft[Part::GEAR_LEFT].append(gear);
        m_aircraft[Part::GEAR_RIGHT].appendMirrored(gear);
        for (const Part part : {Part::PROPELLER, Part::PROPELLER_RIGHT}) {
            const float side = part == Part::PROPELLER ? 1.0f : -1.0f;
            addBlades(
                m_aircraft,
                {.m_part = part,
                 .m_middle = hub * Vec3{side, 1.0f, 1.0f},
                 .m_axis = AHEAD,
                 .m_radius = size,
                 .m_count = countOf(m_aircraft.m_recipe.m_blades),
                 .m_cuts = {
                     {0.10f, 0.16f, 0.50f, 1.05f},
                     {0.22f, 0.24f, 0.22f, 0.95f, -0.02f},
                     {0.45f, 0.36f, 0.10f, 0.72f, -0.05f},
                     {0.70f, 0.37f, 0.07f, 0.56f, 0.0f},
                     {0.90f, 0.29f, 0.05f, 0.46f, 0.09f},
                     {1.00f, 0.16f, 0.05f, 0.42f, 0.17f}}});
        }
    }

    void addFrontLeg() {
        const GearLeg& leg = m_plan.m_frontLeg;
        MeshDraft& draft = m_aircraft[Part::GEAR_FRONT];
        m_dress.addFrontBay({Finish::PAINT});
        addLeg(m_aircraft, draft, leg, {.m_reach = {0.24f, 0.24f}, .m_hasLamp = true});
    }

    void addWindows() {
        m_dress.addPanes(
            {m_dress.corner(1.62f, 2.52f, 0.06f),
             m_dress.cornerAside(1.42f, 0.045f),
             m_dress.cornerAside(2.18f, 0.045f),
             m_dress.corner(2.28f, 3.02f, 0.06f)});
        m_dress.addPanes(
            {m_dress.corner(2.42f, 2.58f, 0.06f),
             m_dress.corner(1.71f, 2.52f, 0.06f),
             m_dress.corner(2.37f, 3.02f, 0.06f),
             m_dress.corner(2.56f, 3.04f, 0.06f)});
        m_dress.addPanes(
            {m_dress.corner(3.05f, 2.72f, 0.09f),
             m_dress.corner(2.51f, 2.60f, 0.06f),
             m_dress.corner(2.65f, 3.04f, 0.06f),
             m_dress.corner(2.95f, 3.03f, 0.10f)});
        m_dress.addWindowRow(
            {.m_first = 5.15f,
             .m_last = 21.6f,
             .m_pitch = WINDOW_PITCH,
             .m_height = 2.86f,
             .m_halfWide = 0.125f,
             .m_halfHigh = 0.175f});
    }

    void addDoors() {
        const DoorPlan& entry = m_plan.m_doors.front();
        m_dress.addOpenDoor(entry.m_part, entry.m_outline, {Finish::PAINT}, 0.36f);
        addSteps(m_aircraft[entry.m_part], entry);
        m_dress.addShutDoor(m_dress.other(m_dress.door(4.45f, 0.30f, 1.90f, 3.10f)), 0.30f);
        const Outline rear = m_dress.door(22.45f, 0.36f, 1.85f, 3.35f);
        m_dress.addShutDoor(rear, 0.36f);
        m_dress.addShutDoor(m_dress.other(rear), 0.36f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.door(24.0f, 0.55f, 2.35f, 3.35f), 0.022f);
    }

    /// The steps on the inside of the door, by which one climbs in when it is down.
    void addSteps(MeshDraft& leaf, const DoorPlan& door) {
        if (!m_aircraft.m_detail.m_hasTrifles) {
            return;
        }
        const float middle = 0.5f * (door.m_outline[0].m_along + door.m_outline[1].m_along);
        for (const float up : evenly(0.12f, 0.92f, 4)) {
            const float place = std::lerp(door.m_outline[0].m_up, door.m_outline[2].m_up, up);
            const SheetPoint wall = m_fuselage.faceAt(place / m_fuselage.girth(), middle);
            leaf.addBox(
                wall.m_position - wall.m_normal * 0.045f, {0.045f, 0.02f, 0.28f}, 0.0f, 0, metal(Metal::ALUMINIUM));
        }
    }

    void addFittings() {
        for (const float station : {6.6f, 19.4f}) {
            addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(station)), UP, 0.30f);
        }
        addAerial(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(7.2f)), -UP, 0.26f);
        for (const float side : {1.0f, -1.0f}) {
            const float along = m_aircraft.along(1.35f);
            const float around = m_fuselage.aroundAt(along, 1.72f + m_plan.m_stations.m_lift);
            const Vec3 foot = m_fuselage.at(side > 0.0f ? around : 0.5f - around, along);
            addRod(m_body, foot, foot + Vec3{0.08f * side, -0.01f, 0.02f}, {0.02f, 0.014f}, 6, own(0x8B9094));
            addRod(
                m_body,
                foot + Vec3{0.08f * side, -0.01f, -0.02f},
                foot + Vec3{0.085f * side, -0.01f, 0.20f},
                {0.013f, 0.009f},
                6,
                metal(Metal::STEEL));
        }
    }

    void addLights() {
        addSignal(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(12.0f)), -UP, 0.075f, Signal::RED_FLASH);
        const Vec3 crown = m_plan.m_tailplane.middleAt(0.0f, 0.3f) + UP * 0.20f;
        addSignal(m_aircraft, m_aircraft[Part::TAIL], crown, UP, 0.075f, Signal::RED_FLASH);
        const Wing& wing = *m_plan.m_wing;
        const auto addSide = [&](Part part, float side, Signal kind) {
            const Vec3 across{side, 1.0f, 1.0f};
            MeshDraft& draft = m_aircraft[part];
            addSignal(
                m_aircraft,
                draft,
                wing.middleAt(0.96f, 0.02f) * across,
                normalize(Vec3{0.5f * side, 0.0f, 1.0f}),
                0.05f,
                kind);
            addSignal(m_aircraft, draft, wing.middleAt(0.96f, 0.98f) * across, -AHEAD, 0.04f, Signal::WHITE_FLASH);
            addSignal(
                m_aircraft, draft, wing.middleAt(wing.shareAside(7.4f), 0.01f) * across, AHEAD, 0.10f, Signal::LANDING);
        };
        addSide(Part::WING_LEFT, 1.0f, Signal::RED);
        addSide(Part::WING_RIGHT, -1.0f, Signal::GREEN);
        const Vec3 rear = m_plan.m_tailplane.middleAt(0.0f, 0.0f) - AHEAD * (1.14f * m_plan.m_tailplane.chordAt(0.0f));
        addSignal(m_aircraft, m_aircraft[Part::TAIL], rear, -AHEAD, 0.04f, Signal::WHITE);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
};

}  // namespace

void addRegionalAirliner(AircraftDraft& aircraft) {
    RegionalAirliner(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
