#include <array>
#include <cmath>
#include <vector>

#include "AircraftBodies.h"
#include "FighterParts.h"
#include "FuselageDress.h"
#include "JetNacelle.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// The strips that glow at night so that others can fly beside it.
constexpr Dress GLOW_STRIP = own(0x9FA68A);
constexpr float TANK_ASIDE = 1.86f;
constexpr float MISSILE_ASIDE = 3.10f;

/// Builds a fighter with one engine, whose intake is below the cockpit.
class Fighter final {
public:
    explicit Fighter(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_duct(*aircraft.m_plan.m_duct),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_ductDress(aircraft, m_body, m_duct),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        const float rear = 13.55f;
        addFighterFuselage(m_aircraft, 2.05f, rear);
        addEndWall(m_aircraft, m_body, m_fuselage, m_aircraft.along(rear), -AHEAD, metal(Metal::SCORCHED));
        addIntake(m_aircraft, m_body, m_duct, m_aircraft.along(11.6f), 1.5f, SMALL_SHEETS);
        addPetalNozzle(m_aircraft, m_body, m_aircraft.at(0.0f, 2.0f, rear), 0.575f * m_plan.m_wide, 0.80f);
        addWings();
        addTail();
        addUndercarriage();
        addStores();
        if (m_isNear) {
            addFittings();
        }
        addLights();
    }

private:
    void addWings() {
        const float height = m_plan.m_wing->middleAt(0.0f, 0.5f).y;
        const auto cut = [&](float aside, float station, float thick) {
            return WingCut{
                .m_front = {aside * m_plan.m_wide, height, m_aircraft.along(station)},
                .m_chord = m_aircraft.along(station) - m_aircraft.along(8.40f),
                .m_thick = thick};
        };
        const Wing strake(
            {cut(0.40f, 3.62f, 0.022f),
             cut(0.60f, 4.62f, 0.020f),
             cut(0.76f, 5.62f, 0.019f),
             cut(0.91f, 6.70f, 0.022f),
             cut(1.05f, 7.74f, 0.030f)});
        addWing(
            m_aircraft, strake, {.m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 8, .m_around = 10}, true);
        const Wing shelf(
            {{.m_front = {0.46f * m_plan.m_wide, height - 0.01f, m_aircraft.along(10.3f)},
              .m_chord = 3.85f,
              .m_thick = 0.050f},
             {.m_front = {0.79f * m_plan.m_wide, height - 0.03f, m_aircraft.along(10.9f)},
              .m_chord = 3.25f,
              .m_thick = 0.045f}});
        addWing(m_aircraft, shelf, {.m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 3}, true);
        addWing(
            m_aircraft,
            *m_plan.m_wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = SMALL_SHEETS,
             .m_lower = SMALL_SHEETS,
             .m_flapDress = SMALL_SHEETS,
             .m_along = 14,
             .m_around = 10},
            true);
    }

    void addTail() {
        addWing(
            m_aircraft,
            m_plan.m_tailplane,
            {.m_part = Part::ELEVATOR_LEFT, .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 8},
            true);
        const Wing& fin = m_plan.m_fin;
        addWing(
            m_aircraft,
            fin,
            {.m_part = Part::TAIL,
             .m_flaps = {m_plan.m_rudder},
             .m_upper = SMALL_SHEETS,
             .m_lower = SMALL_SHEETS,
             .m_flapDress = SMALL_SHEETS,
             .m_along = 12},
            false);
        MeshDraft& tail = m_aircraft[Part::TAIL];
        const auto cut = [&](float height, float station, float wide, float high) {
            return PodCut{m_aircraft.at(0.0f, height, station), wide, high, high, 2.6f};
        };
        const std::array root{
            cut(2.80f, 14.02f, 0.06f, 0.07f),
            cut(2.79f, 13.50f, 0.125f, 0.15f),
            cut(2.76f, 12.20f, 0.135f, 0.19f),
            cut(2.72f, 10.80f, 0.115f, 0.18f),
            cut(2.66f, 9.50f, 0.03f, 0.05f)};
        Pod(root, 0.02f)
            .addTo(
                tail,
                {.m_along = m_aircraft.pieces(16, 4), .m_around = m_aircraft.pieces(16, 5), .m_dress = SMALL_SHEETS});
        if (m_isNear) {
            fin.addTo(
                tail,
                {.m_first = 0.925f,
                 .m_last = 1.0f,
                 .m_along = 2,
                 .m_around = m_aircraft.pieces(9, 3),
                 .m_upper = {Finish::CARGO},
                 .m_lower = {Finish::CARGO},
                 .m_proud = 0.004f});
        }
        const Wing ventral(
            {{.m_front = m_aircraft.at(0.46f, 1.50f, 10.70f), .m_chord = 1.50f, .m_thick = 0.035f},
             {.m_front = m_aircraft.at(0.66f, 0.86f, 11.22f), .m_chord = 0.88f, .m_thick = 0.035f}});
        addWing(m_aircraft, ventral, {.m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 2}, true);
    }

    void addUndercarriage() {
        const GearLeg& front = m_plan.m_frontLeg;
        MeshDraft& leg = m_aircraft[Part::GEAR_FRONT];
        m_ductDress.addFrontBay(SMALL_SHEETS);
        addLeg(m_aircraft, leg, front, {.m_reach = {0.07f, 0.07f}, .m_hasLamp = true});

        const GearLeg& main = m_plan.m_mainLeg;
        MeshDraft gear;
        const float girth = m_duct.girth();
        const float rear = m_aircraft.along(8.62f);
        const float ahead = m_aircraft.along(7.42f);
        const Outline bay{
            {rear, -0.215f * girth, 0.05f},
            {ahead, -0.215f * girth, 0.05f},
            {ahead, -0.110f * girth, 0.05f},
            {rear, -0.110f * girth, 0.05f}};
        m_ductDress.addBay(gear, main, bay, SMALL_SHEETS);
        addPatch(m_aircraft, m_body, m_duct, m_ductDress.other(bay), DARK_ROOM, 0.006f);
        addLeg(m_aircraft, gear, main, {.m_reach = {0.10f, 0.05f}, .m_braceAt = 0.62f});
        m_aircraft[Part::GEAR_LEFT].append(gear);
        m_aircraft[Part::GEAR_RIGHT].appendMirrored(gear);
    }

    void addStores() {
        const Stores stores = m_aircraft.m_recipe.m_stores;
        const Wing& wing = *m_plan.m_wing;
        MeshDraft left;
        const Vec3 tip = wing.middleAt(1.0f, 0.5f) + LEFT * 0.045f;
        addRail(m_aircraft, left, tip, 2.55f);
        if (stores == Stores::MISSILES || stores == Stores::BOTH) {
            addMissile(m_aircraft, left, tip + LEFT * 0.105f + AHEAD * 0.12f, 2.90f);
            addPylon(m_aircraft, left, wing, MISSILE_ASIDE, {0.16f, 0.74f}, 0.20f);
            const Vec3 rail = belowWing(wing, MISSILE_ASIDE, 0.42f, 0.24f);
            addRail(m_aircraft, left, rail, 2.35f);
            addMissile(m_aircraft, left, rail - UP * 0.110f + AHEAD * 0.16f, 2.90f);
        }
        if (stores == Stores::TANKS || stores == Stores::BOTH) {
            addPylon(m_aircraft, left, wing, TANK_ASIDE, {0.10f, 0.72f}, 0.20f);
            addTank(m_aircraft, left, belowWing(wing, TANK_ASIDE, 0.40f, 0.52f), 4.75f, 0.335f);
        }
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
    }

    void addFittings() {
        const Vec3 nose{0.0f, m_fuselage.lines().m_nose.m_height, m_fuselage.lines().m_nose.m_along};
        addRod(m_body, nose - AHEAD * 0.05f, nose + AHEAD * 0.42f, {0.026f, 0.014f}, 8, {Finish::CALIPER});
        addRod(m_body, nose + AHEAD * 0.42f, nose + AHEAD * 0.66f, {0.010f, 0.007f}, 6, metal(Metal::STEEL));
        addBothSides(m_body, [&](MeshDraft& side) {
            const float along = m_aircraft.along(1.62f);
            const SheetPoint face = m_fuselage.faceAt(0.02f, along);
            addRod(side, face.m_position, face.m_position + LEFT * 0.13f, {0.018f, 0.004f}, 6, metal(Metal::STEEL));
        });
        const Outline port{
            m_dress.corner(5.62f, 2.20f, 0.03f),
            m_dress.corner(5.18f, 2.20f, 0.03f),
            m_dress.corner(5.22f, 2.29f, 0.04f),
            m_dress.corner(5.56f, 2.29f, 0.04f)};
        addPatch(m_aircraft, m_body, m_fuselage, port, metal(Metal::SCORCHED), 0.004f);
        for (const float height : {2.10f, 1.86f}) {
            const Outline strip{
                m_dress.corner(height > 2.0f ? 3.35f : 12.95f, height, 0.01f),
                m_dress.corner(height > 2.0f ? 2.45f : 12.25f, height - 0.03f, 0.01f),
                m_dress.corner(height > 2.0f ? 2.45f : 12.25f, height + 0.03f, 0.01f),
                m_dress.corner(height > 2.0f ? 3.35f : 12.95f, height + 0.06f, 0.01f)};
            for (const Outline& outline : {strip, m_dress.other(strip)}) {
                addPatch(m_aircraft, m_body, m_fuselage, outline, GLOW_STRIP, 0.004f);
            }
        }
        const Outline hatch = m_dress.door(9.4f, 0.32f, 2.12f, 2.42f, 0.05f);
        addJoint(m_aircraft, m_body, m_fuselage, hatch, 0.014f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(hatch), 0.014f);
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(7.9f)), UP, 0.20f, own(0x8E959B));
        addAerial(m_aircraft, m_body, m_duct.at(-0.25f, m_aircraft.along(7.0f)), -UP, 0.16f, own(0x8E959B));
        addHook(m_aircraft, m_body, m_aircraft.at(0.0f, 1.36f, 11.9f), m_aircraft.at(0.0f, 1.32f, 13.75f), false);
    }

    void addLights() {
        const float along = m_aircraft.along(4.62f);
        for (const float side : {1.0f, -1.0f}) {
            const Signal kind = side > 0.0f ? Signal::RED : Signal::GREEN;
            const Vec3 face = m_duct.at(side > 0.0f ? 0.0f : 0.5f, along);
            addSignal(m_aircraft, m_body, face, LEFT * side, 0.035f, kind);
            const Vec3 tip = m_plan.m_wing->middleAt(1.0f, 0.5f) + Vec3{0.045f, 0.050f, 0.55f};
            addSignal(
                m_aircraft,
                m_aircraft[side > 0.0f ? Part::WING_LEFT : Part::WING_RIGHT],
                tip * Vec3{side, 1.0f, 1.0f},
                UP,
                0.030f,
                kind);
        }
        addSignal(
            m_aircraft, m_aircraft[Part::TAIL], m_aircraft.at(0.0f, 2.81f, 14.035f), -AHEAD, 0.035f, Signal::WHITE);
        addSignal(
            m_aircraft,
            m_aircraft[Part::TAIL],
            m_plan.m_fin.middleAt(1.0f, 0.45f) + UP * 0.012f,
            UP,
            0.035f,
            Signal::WHITE_FLASH);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    /// What leads the air from below the cockpit to the engine.
    const Fuselage& m_duct;
    MeshDraft& m_body;
    FuselageDress m_dress;
    FuselageDress m_ductDress;
    bool m_isNear = true;
};

}  // namespace

void addFighter(AircraftDraft& aircraft) {
    Fighter(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
