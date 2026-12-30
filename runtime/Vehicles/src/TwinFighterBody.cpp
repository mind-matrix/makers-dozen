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
constexpr Dress GLOW_STRIP = own(0x9FA68A);
constexpr float DUCT_ASIDE = 1.12f;
constexpr float TANK_ASIDE = 2.42f;
constexpr float MISSILE_ASIDE = 3.75f;

/// Builds a fighter with two engines and two fins.
class TwinFighter final {
public:
    explicit TwinFighter(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        const float rear = 16.10f;
        addFighterFuselage(m_aircraft, 1.75f, rear);
        addEndWall(m_aircraft, m_body, m_fuselage, m_aircraft.along(rear), -AHEAD, metal(Metal::SCORCHED));
        addBothSides(m_body, [&](MeshDraft& side) {
            addPetalNozzle(
                m_aircraft, side, m_aircraft.at(0.50f * m_plan.m_wide, 1.98f, rear), 0.465f * m_plan.m_wide, 1.0f);
        });
        addDucts();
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
    void addDucts() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const Fuselage duct(
            {.m_halfWidth =
                 {{along(12.0f), 0.05f},
                  {along(10.8f), 0.20f},
                  {along(9.2f), 0.36f},
                  {along(8.0f), 0.42f},
                  {along(7.30f), 0.40f}},
             .m_top = {{along(12.0f), 2.10f + lift}, {along(9.0f), 2.16f + lift}, {along(7.30f), 2.10f + lift}},
             .m_waist = {{along(12.0f), 1.86f + lift}, {along(7.30f), 1.72f + lift}},
             .m_foot =
                 {{along(12.0f), 1.50f + lift},
                  {along(10.6f), 1.30f + lift},
                  {along(9.0f), 1.23f + lift},
                  {along(7.30f), 1.30f + lift}},
             .m_upper = {{0.0f, 3.4f}},
             .m_lower = {{0.0f, 2.5f}},
             .m_tail = {along(12.0f), 1.86f + lift, 0.0f},
             .m_nose = {along(7.30f), 1.72f + lift, 0.0f}});
        MeshDraft left;
        addIntake(m_aircraft, left, duct, along(12.0f), 1.5f, SMALL_SHEETS);
        left.place({}, LEFT * (DUCT_ASIDE * m_plan.m_wide));
        const Wing splitter(
            {{.m_front = m_aircraft.at(0.68f * m_plan.m_wide, 1.32f, 7.02f), .m_chord = 1.25f, .m_thick = 0.022f},
             {.m_front = m_aircraft.at(0.68f * m_plan.m_wide, 2.14f, 6.88f), .m_chord = 1.40f, .m_thick = 0.022f}});
        splitter.addTo(
            left,
            {.m_along = 1, .m_around = 3, .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_closesFirst = true});
        m_body.append(left);
        m_body.appendMirrored(left);
    }

    void addWings() {
        const float height = m_plan.m_wing->middleAt(0.0f, 0.5f).y;
        const auto cut = [&](float aside, float station, float thick) {
            return WingCut{
                .m_front = {aside * m_plan.m_wide, height, m_aircraft.along(station)},
                .m_chord = m_aircraft.along(station) - m_aircraft.along(10.60f),
                .m_thick = thick};
        };
        const Wing strake(
            {cut(0.48f, 3.45f, 0.016f),
             cut(0.74f, 4.15f, 0.014f),
             cut(0.94f, 5.10f, 0.014f),
             cut(1.08f, 6.20f, 0.015f),
             cut(1.22f, 7.30f, 0.018f),
             cut(1.40f, 8.35f, 0.026f),
             cut(1.60f, 9.12f, 0.040f)});
        addWing(
            m_aircraft,
            strake,
            {.m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 12, .m_around = 10},
            true);
        if (m_isNear) {
            addBothSides(m_body, [&](MeshDraft& side) {
                const Wing fence(
                    {{.m_front = {1.12f * m_plan.m_wide, height + 0.01f, m_aircraft.along(7.35f)},
                      .m_chord = 0.82f,
                      .m_thick = 0.02f},
                     {.m_front = {1.12f * m_plan.m_wide, height + 0.26f, m_aircraft.along(7.55f)},
                      .m_chord = 0.56f,
                      .m_thick = 0.02f}});
                fence.addTo(side, {.m_along = 1, .m_around = 3, .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS});
            });
        }
        addWing(
            m_aircraft,
            *m_plan.m_wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = SMALL_SHEETS,
             .m_lower = SMALL_SHEETS,
             .m_flapDress = SMALL_SHEETS,
             .m_along = 16,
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
            true);
        if (!m_isNear) {
            return;
        }
        addBothSides(m_aircraft[Part::TAIL], [&](MeshDraft& side) {
            fin.addTo(
                side,
                {.m_first = 0.90f,
                 .m_last = 1.0f,
                 .m_along = 2,
                 .m_around = m_aircraft.pieces(9, 3),
                 .m_upper = {Finish::CARGO},
                 .m_lower = {Finish::CARGO},
                 .m_proud = 0.004f});
            for (const float up : {0.865f, 0.72f}) {
                const Vec3 rear = fin.middleAt(up, 1.0f);
                const std::array cuts{
                    PodCut{rear - AHEAD * 0.10f, 0.02f, 0.02f, 0.02f},
                    PodCut{rear + AHEAD * 0.02f, 0.045f, 0.045f, 0.045f},
                    PodCut{rear + AHEAD * 0.32f, 0.045f, 0.045f, 0.045f},
                    PodCut{rear + AHEAD * 0.52f, 0.01f, 0.01f, 0.01f}};
                Pod(cuts, 0.01f).addTo(side, {.m_along = 6, .m_around = 10, .m_dress = {Finish::PAINT}});
            }
        });
    }

    void addUndercarriage() {
        const GearLeg& front = m_plan.m_frontLeg;
        MeshDraft& leg = m_aircraft[Part::GEAR_FRONT];
        m_dress.addFrontBay(SMALL_SHEETS);
        addLeg(m_aircraft, leg, front, {.m_reach = {0.22f, 0.22f}, .m_hasLamp = true});
        if (m_isNear) {
            const Vec3 foot = front.m_axle + Vec3{0.0f, 0.10f, 0.08f};
            const Vec3 end = front.m_axle + Vec3{0.0f, 0.34f, 0.32f};
            for (const float side : {-1.0f, 1.0f}) {
                addRod(leg, foot + LEFT * (0.05f * side), end + LEFT * (0.03f * side), {0.018f, 0.018f}, 6, LEG_PAINT);
            }
            addRod(leg, end - LEFT * 0.10f, end + LEFT * 0.10f, {0.022f, 0.022f}, 8, LEG_PAINT);
        }

        const GearLeg& main = m_plan.m_mainLeg;
        MeshDraft gear;
        const float girth = m_fuselage.girth();
        const float rear = m_aircraft.along(11.05f);
        const float ahead = m_aircraft.along(9.75f);
        const Outline bay{
            {rear, -0.235f * girth, 0.05f},
            {ahead, -0.235f * girth, 0.05f},
            {ahead, -0.172f * girth, 0.05f},
            {rear, -0.172f * girth, 0.05f}};
        m_dress.addBay(gear, main, bay, SMALL_SHEETS);
        addPatch(m_aircraft, m_body, m_fuselage, m_dress.other(bay), DARK_ROOM, 0.006f);
        const Vec3 way = main.m_axle - main.m_hinge;
        addLeg(m_aircraft, gear, main, {.m_reach = {0.10f, 0.04f}, .m_braceAt = 0.42f});
        addRod(
            gear,
            main.m_hinge + Vec3{0.02f, 0.02f, -0.62f},
            main.m_hinge + way * 0.86f + UP * 0.05f,
            {0.042f, 0.034f},
            m_aircraft.pieces(8, 3),
            metal(Metal::ALUMINIUM));
        m_aircraft[Part::GEAR_LEFT].append(gear);
        m_aircraft[Part::GEAR_RIGHT].appendMirrored(gear);
    }

    void addStores() {
        const Stores stores = m_aircraft.m_recipe.m_stores;
        const Wing& wing = *m_plan.m_wing;
        MeshDraft left;
        const Vec3 tip = wing.middleAt(1.0f, 0.5f) + LEFT * 0.045f;
        addRail(m_aircraft, left, tip, 2.75f);
        if (stores == Stores::MISSILES || stores == Stores::BOTH) {
            addMissile(m_aircraft, left, tip + LEFT * 0.105f + AHEAD * 0.12f, 2.90f);
            addPylon(m_aircraft, left, wing, MISSILE_ASIDE, {0.14f, 0.70f}, 0.24f);
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 rail = belowWing(wing, MISSILE_ASIDE, 0.42f, 0.24f) + LEFT * (0.075f * side);
                addRail(m_aircraft, left, rail, 2.35f);
                addMissile(m_aircraft, left, rail + Vec3{0.075f * side, -0.085f, 0.16f}, 2.90f);
            }
        }
        if (stores == Stores::TANKS || stores == Stores::BOTH) {
            addPylon(m_aircraft, left, wing, TANK_ASIDE, {0.10f, 0.70f}, 0.24f);
            addTank(m_aircraft, left, belowWing(wing, TANK_ASIDE, 0.40f, 0.56f), 4.70f, 0.345f);
            const Vec3 below{0.0f, m_fuselage.at(-0.25f, m_aircraft.along(8.4f)).y, m_aircraft.along(8.4f)};
            m_body.addBox(
                below - UP * 0.04f, {0.055f, 0.09f, 0.75f}, 0.02f, m_aircraft.m_detail.m_edgeSteps, SMALL_SHEETS);
            addTank(m_aircraft, m_body, below - UP * 0.42f, 4.70f, 0.330f);
        }
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
    }

    void addFittings() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const float along = m_aircraft.along(1.95f);
            const Vec3 foot = m_fuselage.at(-0.10f, along);
            const Vec3 elbow = foot + Vec3{0.05f, -0.10f, 0.03f};
            addRod(side, foot, elbow, {0.020f, 0.014f}, 6, metal(Metal::STEEL));
            addRod(side, elbow - AHEAD * 0.02f, elbow + AHEAD * 0.24f, {0.014f, 0.008f}, 6, metal(Metal::STEEL));
        });
        const std::array<std::array<float, 3>, 2> strips{{{3.20f, 2.25f, 2.02f}, {14.60f, 13.70f, 2.06f}}};
        for (const auto& [rear, front, height] : strips) {
            const Outline strip{
                m_dress.corner(rear, height, 0.01f),
                m_dress.corner(front, height - 0.02f, 0.01f),
                m_dress.corner(front, height + 0.04f, 0.01f),
                m_dress.corner(rear, height + 0.06f, 0.01f)};
            for (const Outline& outline : {strip, m_dress.other(strip)}) {
                addPatch(m_aircraft, m_body, m_fuselage, outline, GLOW_STRIP, 0.004f);
            }
        }
        for (const float station : {1.98f, 2.12f, 2.26f}) {
            addWindow(
                m_aircraft,
                m_body,
                m_fuselage,
                {m_aircraft.along(station), 0.25f * m_fuselage.girth()},
                0.045f,
                0.03f,
                metal(Metal::SCORCHED),
                0.004f);
        }
        const Outline hatch = m_dress.door(4.35f, 0.42f, 1.55f, 1.86f, 0.05f);
        addJoint(m_aircraft, m_body, m_fuselage, hatch, 0.014f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(hatch), 0.014f);
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(9.2f)), UP, 0.24f, own(0x8E959B));
        addAerial(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(3.05f)), -UP, 0.20f, own(0x8E959B));
        addHook(
            m_aircraft,
            m_body,
            m_fuselage.at(-0.25f, m_aircraft.along(12.6f)),
            m_aircraft.at(0.0f, 1.36f, 16.55f),
            true);
    }

    void addLights() {
        for (const float side : {1.0f, -1.0f}) {
            const Signal kind = side > 0.0f ? Signal::RED : Signal::GREEN;
            const Vec3 tip = m_plan.m_wing->middleAt(1.0f, 0.5f) + Vec3{0.045f, 0.050f, 0.60f};
            addSignal(
                m_aircraft,
                m_aircraft[side > 0.0f ? Part::WING_LEFT : Part::WING_RIGHT],
                tip * Vec3{side, 1.0f, 1.0f},
                UP,
                0.030f,
                kind);
            if (!m_aircraft.m_detail.m_hasMarks) {
                continue;
            }
            const Vec3 fin = m_plan.m_fin.middleAt(0.865f, 1.0f) - AHEAD * 0.105f;
            addSignal(
                m_aircraft,
                m_aircraft[Part::TAIL],
                fin * Vec3{side, 1.0f, 1.0f},
                -AHEAD,
                0.022f,
                side > 0.0f ? Signal::WHITE : Signal::RED_FLASH);
        }
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
};

}  // namespace

void addTwinFighter(AircraftDraft& aircraft) {
    TwinFighter(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
