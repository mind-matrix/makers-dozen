#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "AircraftBodies.h"
#include "FuselageDress.h"
#include "JetNacelle.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How far apart the windows of the passengers are, and half their size.
constexpr float WINDOW_PITCH = 0.533f;
constexpr float WINDOW_HALF_WIDE = 0.118f;
constexpr float WINDOW_HALF_HIGH = 0.170f;
/// Where the hatches over the wings are.
constexpr std::array HATCHES{14.74f, 15.67f};
constexpr Dress WING_GREY = largeSheets(0xAEB3B7);

/// Builds an airliner with a jet engine below each wing.
class Airliner final {
public:
    explicit Airliner(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        addFuselage();
        addFairing();
        addWings();
        addTail();
        addEngines();
        addUndercarriage();
        addCockpitWindows();
        addCabinWindows();
        if (m_isNear) {
            addDoors();
            addFittings();
        }
        addLights();
    }

private:
    void addFuselage() {
        const FuselageLines& lines = m_fuselage.lines();
        const float front = m_aircraft.along(6.8f);
        const std::size_t around = m_aircraft.pieces(72, 12);
        FuselageMesh mesh{
            .m_first = lines.m_tail.m_along,
            .m_last = front,
            .m_along = m_aircraft.pieces(46, 7),
            .m_around = around,
            .m_dress = LARGE_SHEETS};
        m_fuselage.addTo(m_body, mesh);
        mesh.m_first = front;
        mesh.m_last = lines.m_nose.m_along;
        mesh.m_along = m_aircraft.pieces(34, 6);
        m_fuselage.addTo(m_body, mesh);
        const Vec3 end{0.0f, lines.m_tail.m_height, lines.m_tail.m_along};
        const std::array pipe{
            LathePoint{0.0f, -0.10f, 0.2f},
            LathePoint{0.15f, -0.08f, 0.3f},
            LathePoint{0.16f, 0.10f},
            LathePoint{0.24f, -0.02f}};
        m_body.addSmoothLathe(end, -AHEAD, pipe, m_aircraft.pieces(20, 6), metal(Metal::SCORCHED));
    }

    /// The bulge under the roots of the wings.
    void addFairing() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const float wide = m_plan.m_wide;
        const Fuselage belly(
            {.m_halfWidth =
                 {{along(20.6f), 1.30f * wide},
                  {along(18.6f), 2.20f * wide},
                  {along(17.0f), 2.32f * wide},
                  {along(15.0f), 2.20f * wide},
                  {along(11.6f), 1.98f * wide},
                  {along(9.8f), 1.35f * wide}},
             .m_top = {{along(20.6f), 2.55f + lift}, {along(15.0f), 2.95f + lift}, {along(9.8f), 2.50f + lift}},
             .m_waist = {{along(20.6f), 2.10f + lift}, {along(15.0f), 2.12f + lift}, {along(9.8f), 2.05f + lift}},
             .m_foot =
                 {{along(20.6f), 1.62f + lift},
                  {along(18.0f), 1.42f + lift},
                  {along(12.0f), 1.42f + lift},
                  {along(9.8f), 1.64f + lift}},
             .m_upper = {{0.0f, 2.2f}},
             .m_lower = {{0.0f, 4.2f}},
             .m_tail = {along(20.6f), 1.95f + lift, 1.6f},
             .m_nose = {along(9.8f), 1.95f + lift, 1.6f}});
        const float middle = along(15.0f);
        FuselageMesh mesh{
            .m_first = belly.lines().m_tail.m_along,
            .m_last = middle,
            .m_from = -0.46f,
            .m_to = 0.14f,
            .m_along = m_aircraft.pieces(12, 3),
            .m_around = m_aircraft.pieces(22, 5),
            .m_dress = LARGE_SHEETS};
        mesh.m_from = -0.40f;
        mesh.m_to = 0.90f;
        mesh.m_around = m_aircraft.pieces(34, 6);
        belly.addTo(m_body, mesh);
        mesh.m_first = middle;
        mesh.m_last = belly.lines().m_nose.m_along;
        belly.addTo(m_body, mesh);
    }

    void addWings() {
        const Wing& wing = *m_plan.m_wing;
        const bool hasWinglets = m_aircraft.m_recipe.m_wingTips == WingTips::WINGLETS;
        const float bend = hasWinglets ? wing.shareOf(5) : 1.0f;
        addWing(
            m_aircraft,
            wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = WING_GREY,
             .m_lower = WING_GREY,
             .m_flapDress = largeSheets(0xA2A8AC),
             .m_along = 26,
             .m_around = 11,
             .m_last = bend,
             .m_edge = metal(Metal::ALUMINIUM),
             .m_edgeWidth = 0.055f},
            true);
        MeshDraft extras;
        if (hasWinglets) {
            wing.addTo(
                extras,
                {.m_first = bend,
                 .m_along = m_aircraft.pieces(6, 2),
                 .m_around = m_aircraft.pieces(9, 2),
                 .m_upper = {Finish::PAINT},
                 .m_lower = {Finish::CARGO}});
        }
        if (!m_aircraft.m_detail.m_isFar) {
            for (const float aside : {4.35f, 8.4f, 11.7f}) {
                addTrackFairing(extras, wing, wing.shareAside(aside));
            }
        }
        m_aircraft[Part::WING_LEFT].append(extras);
        m_aircraft[Part::WING_RIGHT].appendMirrored(extras);
    }

    /// The slim body under a wing that the flaps run on.
    void addTrackFairing(MeshDraft& draft, const Wing& wing, float along) {
        const float chord = wing.chordAt(along);
        const auto under = [&](float share, float below) {
            return wing.at(along, std::min(share, 1.0f), false) - UP * below -
                   AHEAD * (std::max(share - 1.0f, 0.0f) * chord);
        };
        const float size = std::clamp(0.05f * chord, 0.09f, 0.20f);
        const std::array cuts{
            PodCut{under(1.16f, 0.4f * size), 0.12f * size, 0.10f * size, 0.10f * size},
            PodCut{under(1.02f, 0.5f * size), 0.55f * size, 0.6f * size, 0.6f * size},
            PodCut{under(0.80f, 0.8f * size), 0.85f * size, 1.3f * size, 1.0f * size},
            PodCut{under(0.60f, 0.3f * size), 0.60f * size, 0.9f * size, 0.8f * size},
            PodCut{under(0.46f, -0.1f * size), 0.10f * size, 0.10f * size, 0.10f * size}};
        Pod(cuts, 0.1f * size)
            .addTo(
                draft,
                {.m_along = m_aircraft.pieces(10, 4), .m_around = m_aircraft.pieces(12, 4), .m_dress = own(0xAEB3B7)});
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
             .m_along = 10,
             .m_edge = metal(Metal::ALUMINIUM),
             .m_edgeWidth = 0.05f},
            true);
        addWing(
            m_aircraft,
            m_plan.m_fin,
            {.m_part = Part::TAIL,
             .m_flaps = {m_plan.m_rudder},
             .m_upper = LARGE_SHEETS,
             .m_lower = LARGE_SHEETS,
             .m_flapDress = LARGE_SHEETS,
             .m_along = 14,
             .m_edge = metal(Metal::ALUMINIUM),
             .m_edgeWidth = 0.035f},
            false);
    }

    void addEngines() {
        MeshDraft left;
        addJetNacelle(m_aircraft, left, {.m_lip = m_plan.m_engine, .m_radius = 1.16f, .m_length = 4.25f});
        const Wing& wing = *m_plan.m_wing;
        const float share = wing.shareAside(m_plan.m_engine.x);
        const Vec3 front = wing.at(share, 0.0f, true);
        const Vec3 under = wing.at(share, 0.45f, false);
        const float top = m_plan.m_engine.y + 0.92f;
        const Outline side{
            {m_plan.m_engine.z - 1.05f, top, 0.10f},
            {front.z + 0.10f, front.y + 0.02f, 0.10f},
            {front.z - 0.30f, front.y + 0.10f, 0.05f},
            {under.z, under.y + 0.06f, 0.02f},
            {under.z - 0.75f, under.y - 0.02f, 0.02f},
            {m_plan.m_engine.z - 5.05f, m_plan.m_engine.y + 0.46f, 0.10f},
            {m_plan.m_engine.z - 4.0f, m_plan.m_engine.y + 0.50f, 0.05f}};
        addPlate(
            left,
            m_aircraft.m_detail,
            {m_plan.m_engine.x + 0.17f, 0.0f, 0.0f},
            side,
            {},
            0.34f,
            {Finish::CALIPER},
            0.09f);
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
    }

    void addUndercarriage() {
        const GearLeg& front = m_plan.m_frontLeg;
        MeshDraft& leg = m_aircraft[Part::GEAR_FRONT];
        m_dress.addFrontBay({Finish::PAINT});
        addLeg(m_aircraft, leg, front, {.m_reach = {0.30f, 0.30f}, .m_hasLamp = true});

        const GearLeg& main = m_plan.m_mainLeg;
        const Wing& wing = *m_plan.m_wing;
        const std::array span{wing.shareAside(1.90f), wing.shareAside(3.95f)};
        const auto chordOf = [&](float station) {
            const float place = wing.shareAside(3.0f);
            return (wing.middleAt(place, 0.0f).z - m_aircraft.along(station)) / wing.chordAt(place);
        };
        const std::array chord{chordOf(16.95f), chordOf(17.65f)};
        MeshDraft left;
        for (const Part part : {Part::WING_LEFT, Part::WING_RIGHT}) {
            MeshDraft bay;
            addLowerPatch(m_aircraft, bay, wing, span, chord, DARK_ROOM, 0.010f);
            part == Part::WING_LEFT ? m_aircraft[part].append(bay) : m_aircraft[part].appendMirrored(bay);
        }
        MeshDraft cover;
        addLowerPatch(m_aircraft, cover, wing, span, chord, WING_GREY, 0.024f);
        unfold(cover, main);
        left.append(cover);
        left.append(turnedOver(cover, BAY_PAINT));
        addLeg(m_aircraft, left, main, {.m_reach = {0.42f, 0.42f}});
        addRod(
            left,
            main.m_hinge + (main.m_axle - main.m_hinge) * 0.25f,
            main.m_hinge + (main.m_axle - main.m_hinge) * 0.25f + LEFT * 0.24f,
            {0.04f, 0.04f},
            6,
            LEG_PAINT);
        m_aircraft[Part::GEAR_LEFT].append(left);
        m_aircraft[Part::GEAR_RIGHT].appendMirrored(left);
    }

    void addCockpitWindows() {
        m_dress.addPanes(
            {m_dress.corner(2.02f, 4.32f, 0.06f),
             m_dress.cornerAside(1.60f, 0.055f),
             m_dress.cornerAside(2.50f, 0.055f),
             m_dress.corner(2.66f, 4.96f, 0.06f)});
        m_dress.addPanes(
            {m_dress.corner(2.98f, 4.36f, 0.06f),
             m_dress.corner(2.12f, 4.32f, 0.06f),
             m_dress.corner(2.76f, 4.96f, 0.06f),
             m_dress.corner(3.06f, 4.96f, 0.06f)});
        m_dress.addPanes(
            {m_dress.corner(3.70f, 4.50f, 0.10f),
             m_dress.corner(3.07f, 4.37f, 0.06f),
             m_dress.corner(3.15f, 4.96f, 0.06f),
             m_dress.corner(3.56f, 4.96f, 0.12f)});
        if (m_aircraft.m_detail.m_hasTrifles) {
            for (const float side : {1.0f, -1.0f}) {
                const Vec3 foot = m_fuselage.at(0.25f - side * 0.035f, m_aircraft.along(1.58f));
                const Vec3 tip = m_fuselage.at(0.25f - side * 0.10f, m_aircraft.along(1.88f));
                addRod(
                    m_body, foot + UP * 0.02f, tip + UP * 0.03f + AHEAD * 0.02f, {0.012f, 0.007f}, 5, {Finish::TRIM});
            }
        }
    }

    void addCabinWindows() {
        const auto isAt = [&](float along, float station, float half) {
            return std::abs(along - m_aircraft.along(station)) < half;
        };
        m_dress.addWindowRow(
            {.m_first = 6.05f,
             .m_last = 28.9f,
             .m_pitch = WINDOW_PITCH,
             .m_height = 4.24f,
             .m_halfWide = WINDOW_HALF_WIDE,
             .m_halfHigh = WINDOW_HALF_HIGH,
             .m_isTaken = [&](float along) {
                 return std::ranges::any_of(HATCHES, [&](float station) { return isAt(along, station, 0.42f); });
             }});
    }

    void addDoors() {
        const DoorPlan& entry = m_plan.m_doors.front();
        m_dress.addOpenDoor(entry.m_part, entry.m_outline, {Finish::PAINT});
        m_dress.addShutDoor(m_dress.other(entry.m_outline));
        for (const float station : HATCHES) {
            const Outline hatch = m_dress.door(station, 0.26f, 3.62f, 4.62f);
            const Corner pane = m_dress.corner(station, 4.24f);
            for (const bool isLeft : {true, false}) {
                addJoint(m_aircraft, m_body, m_fuselage, isLeft ? hatch : m_dress.other(hatch), 0.022f);
                addWindow(
                    m_aircraft,
                    m_body,
                    m_fuselage,
                    {pane.m_along, isLeft ? pane.m_up : 0.5f * m_fuselage.girth() - pane.m_up},
                    WINDOW_HALF_WIDE,
                    WINDOW_HALF_HIGH,
                    {Finish::DARK_GLASS},
                    0.006f);
            }
        }
        const Outline rear = m_dress.door(29.65f, 0.40f, 3.20f, 5.00f);
        m_dress.addShutDoor(rear);
        m_dress.addShutDoor(m_dress.other(rear));
        for (const float station : {8.0f, 22.5f}) {
            addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(m_dress.door(station, 0.85f, 2.02f, 3.05f)), 0.022f);
        }
    }

    void addFittings() {
        for (const float station : {8.8f, 21.0f}) {
            addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(station)), UP, 0.34f);
        }
        addAerial(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(8.1f)), -UP, 0.30f);
        for (const float side : {1.0f, -1.0f}) {
            for (const float height : {2.95f, 2.75f}) {
                const float along = m_aircraft.along(1.9f);
                const float around = m_fuselage.aroundAt(along, height + m_plan.m_stations.m_lift);
                const Vec3 foot = m_fuselage.at(side > 0.0f ? around : 0.5f - around, along);
                addRod(m_body, foot, foot + Vec3{0.09f * side, -0.01f, 0.03f}, {0.022f, 0.016f}, 6, own(0x8B9094));
                addRod(
                    m_body,
                    foot + Vec3{0.09f * side, -0.01f, -0.02f},
                    foot + Vec3{0.095f * side, -0.01f, 0.24f},
                    {0.014f, 0.010f},
                    6,
                    metal(Metal::STEEL));
            }
        }
        const Corner middle = m_dress.corner(6.1f, 3.50f);
        for (const float up : {middle.m_up, 0.5f * m_fuselage.girth() - middle.m_up}) {
            addWindow(
                m_aircraft, m_body, m_fuselage, {middle.m_along, up}, 0.14f, 0.14f, metal(Metal::ALUMINIUM), 0.003f);
        }
    }

    void addLights() {
        if (!m_isNear) {
            return;
        }
        addSignal(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(13.0f)), UP, 0.09f, Signal::RED_FLASH);
        addSignal(m_aircraft, m_body, m_aircraft.at(0.0f, 1.42f, 15.0f), -UP, 0.09f, Signal::RED_FLASH);
        const Wing& wing = *m_plan.m_wing;
        const bool hasWinglets = m_aircraft.m_recipe.m_wingTips == WingTips::WINGLETS;
        const float place = hasWinglets ? wing.shareOf(4) : 0.985f;
        const Vec3 tip = wing.middleAt(place, 0.10f);
        const Vec3 rear = wing.middleAt(place, 0.97f);
        const auto addSide = [&](Part part, float side, Signal kind) {
            const Vec3 across{side, 1.0f, 1.0f};
            addSignal(
                m_aircraft,
                m_aircraft[part],
                tip * across + AHEAD * 0.10f,
                normalize(Vec3{0.4f * side, 0.0f, 1.0f}),
                0.055f,
                kind);
            addSignal(m_aircraft, m_aircraft[part], rear * across, -AHEAD, 0.045f, Signal::WHITE_FLASH);
            const float root = wing.shareAside(2.75f);
            addSignal(
                m_aircraft, m_aircraft[part], wing.middleAt(root, 0.012f) * across, AHEAD, 0.14f, Signal::LANDING);
        };
        addSide(Part::WING_LEFT, 1.0f, Signal::RED);
        addSide(Part::WING_RIGHT, -1.0f, Signal::GREEN);
        addSignal(
            m_aircraft,
            m_body,
            m_fuselage.at(0.25f, m_fuselage.lines().m_tail.m_along + 0.04f),
            -AHEAD,
            0.045f,
            Signal::WHITE);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
};

}  // namespace

void addAirliner(AircraftDraft& aircraft) {
    Airliner(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
