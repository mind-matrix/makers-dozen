#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "AircraftBodies.h"
#include "AircraftCabin.h"
#include "FuselageDress.h"
#include "Pod.h"
#include "PropellerNose.h"
#include "Seat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float CABIN_BEGINS = 1.45f;
constexpr float CABIN_ENDS = 4.85f;
constexpr Dress FLOAT_METAL = smallSheets(0x969CA1);
constexpr Dress WALKWAY = own(0x1F2123);
constexpr float DECK_RISE = 0.020f;

/// Builds an aircraft with a high wing on two floats.
class Floatplane final {
public:
    explicit Floatplane(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_float(*aircraft.m_plan.m_hull),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        addFuselage();
        addMiddle();
        addPropellerNose(m_aircraft, m_body, {.m_hub = m_plan.m_engine, .m_radius = 0.58f * m_plan.m_wide});
        addNosePropeller(m_aircraft, Part::PROPELLER, m_plan.m_engine, m_plan.m_frame.m_aircraft.m_propellerRadius);
        addWings();
        addTail();
        addBothSides(m_body, [&](MeshDraft& side) { addFloat(side); });
        addBars();
        if (m_isNear) {
            addFittings();
        }
        addLights();
    }

private:
    void addFuselage() {
        const FuselageLines& lines = m_fuselage.lines();
        m_fuselage.addTo(
            m_body,
            {.m_first = m_aircraft.along(CABIN_BEGINS),
             .m_last = lines.m_nose.m_along,
             .m_along = m_aircraft.pieces(6, 2),
             .m_around = m_aircraft.piecesAround(),
             .m_dress = SMALL_SHEETS});
        m_fuselage.addTo(
            m_body,
            {.m_first = lines.m_tail.m_along,
             .m_last = m_aircraft.along(CABIN_ENDS),
             .m_along = m_aircraft.pieces(20, 5),
             .m_around = m_aircraft.pieces(36, 8),
             .m_dress = SMALL_SHEETS});
    }

    void addMiddle() {
        const float rear = m_aircraft.along(CABIN_ENDS);
        const float front = m_aircraft.along(CABIN_BEGINS);
        const float quarter = 0.25f * m_fuselage.girth();
        const CabinPlan cabin{
            .m_skin = {{rear, -quarter, 0.0f}, {front, -quarter, 0.0f}, {front, quarter, 0.0f}, {rear, quarter, 0.0f}},
            .m_panes =
                {{m_dress.corner(2.14f, 2.74f, 0.06f),
                  m_dress.cornerAside(1.90f, 0.36f, 0.05f),
                  m_dress.cornerAside(1.88f, 0.025f, 0.02f),
                  m_dress.cornerAside(2.40f, 0.025f, 0.02f),
                  m_dress.corner(2.37f, 3.06f, 0.05f)},
                 m_dress.door(4.46f, 0.21f, 2.46f, 2.86f, 0.12f)},
            .m_rear = rear,
            .m_front = m_aircraft.along(1.60f),
            .m_floor = m_plan.m_floor,
            .m_inside = own(0x9A9890)};
        addCabin(m_aircraft, m_fuselage, cabin);
        if (!m_aircraft.m_detail.m_hasInterior) {
            return;
        }
        addFlightDeck(
            m_aircraft,
            {.m_board = m_aircraft.at(0.0f, 2.52f, 2.06f),
             .m_halfWide = 0.50f,
             .m_halfHigh = 0.17f,
             .m_screens = 1,
             .m_floor = m_plan.m_floor});
        for (const float side : {-0.30f, 0.30f}) {
            addCabinSeat(
                m_aircraft,
                {.m_hips = m_aircraft.at(side, 2.08f, 3.92f),
                 .m_halfWide = 0.24f,
                 .m_lean = 0.18f,
                 .m_bolster = 0.01f,
                 .m_headRests = 1,
                 .m_floor = m_plan.m_floor});
        }
    }

    void addWings() {
        const Wing& wing = *m_plan.m_wing;
        addWing(
            m_aircraft,
            wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = SMALL_SHEETS,
             .m_lower = SMALL_SHEETS,
             .m_flapDress = SMALL_SHEETS,
             .m_along = 18,
             .m_around = 10},
            true);
        MeshDraft left;
        const float reach = wing.shareAside(3.25f);
        const Vec3 foot = m_plan.m_stations.at(0.62f * m_plan.m_wide, 1.72f, 2.80f);
        addStrut(m_aircraft, left, foot, wing.at(reach, 0.32f, false) + UP * 0.03f, 0.17f, 0.055f, SMALL_SHEETS);
        const Vec3 lamp = wing.at(wing.shareAside(4.6f), 0.0f, true);
        const std::array glass{LathePoint{0.085f, -0.02f}, LathePoint{0.075f, 0.012f}, LathePoint{0.0f, 0.026f}};
        left.addSmoothLathe(lamp - AHEAD * 0.01f, AHEAD, glass, m_aircraft.pieces(16, 5), signal(Signal::LANDING));
        if (m_isNear) {
            const Vec3 pipe = wing.at(wing.shareAside(5.4f), 0.10f, false);
            addRod(left, pipe + UP * 0.01f, pipe - UP * 0.14f, {0.011f, 0.011f}, 6, metal(Metal::STEEL));
            addRod(
                left, pipe - UP * 0.135f, pipe - UP * 0.135f + AHEAD * 0.30f, {0.011f, 0.007f}, 6, metal(Metal::STEEL));
            for (const float aside : {1.4f, 3.3f, 4.6f, 6.2f}) {
                const Vec3 bracket = wing.at(wing.shareAside(aside), 0.76f, false);
                left.addBox(bracket - UP * 0.035f, {0.012f, 0.045f, 0.10f}, 0.006f, 1, SMALL_SHEETS);
            }
        }
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
    }

    void addTail() {
        const WingBuild build{
            .m_part = Part::TAIL, .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_flapDress = SMALL_SHEETS};
        WingBuild plane = build;
        plane.m_flaps = {m_plan.m_elevator};
        plane.m_along = 10;
        addWing(m_aircraft, m_plan.m_tailplane, plane, true);
        WingBuild fin = build;
        fin.m_flaps = {m_plan.m_rudder};
        fin.m_along = 12;
        addWing(m_aircraft, m_plan.m_fin, fin, false);
        MeshDraft& tail = m_aircraft[Part::TAIL];
        addFinRoot(tail);
        addBothSides(tail, [&](MeshDraft& side) {
            const Wing& level = m_plan.m_tailplane;
            const Vec3 at = level.middleAt(level.shareAside(1.92f), 0.10f);
            const Wing finlet(
                {{.m_front = at + Vec3{0.0f, -0.34f, -0.20f}, .m_chord = 0.42f, .m_thick = 0.06f},
                 {.m_front = at + Vec3{0.0f, -0.05f, 0.0f}, .m_chord = 0.66f, .m_thick = 0.05f},
                 {.m_front = at + Vec3{0.0f, 0.36f, -0.24f}, .m_chord = 0.40f, .m_thick = 0.06f}});
            finlet.addTo(
                side,
                {.m_along = m_aircraft.pieces(4, 2),
                 .m_around = m_aircraft.pieces(6, 2),
                 .m_upper = {Finish::CARGO, 2},
                 .m_lower = {Finish::CARGO, 2},
                 .m_closesFirst = true});
        });
    }

    /// The low fin that leads up to the fin.
    void addFinRoot(MeshDraft& tail) {
        const auto top = [&](float station) {
            const float along = m_aircraft.along(station);
            return Vec3{0.0f, m_fuselage.lines().m_top.at(along), along};
        };
        const Vec3 join = m_plan.m_fin.middleAt(m_plan.m_fin.shareOf(2), 0.0f);
        const float share = m_plan.m_fin.shareOf(1) + 0.18f;
        const Vec3 meet = m_plan.m_fin.middleAt(std::min(share, m_plan.m_fin.shareOf(2)), 0.02f);
        const Wing root(
            {{.m_front = top(5.7f) - UP * 0.06f, .m_chord = 2.9f, .m_thick = 0.030f},
             {.m_front = top(6.7f) + UP * 0.10f, .m_chord = 1.9f, .m_thick = 0.040f},
             {.m_front = {0.0f, 0.5f * (meet.y + top(7.4f).y + 0.2f), meet.z + 0.14f},
              .m_chord = 0.9f,
              .m_thick = 0.070f},
             {.m_front = {0.0f, std::min(join.y, meet.y + 0.04f), meet.z}, .m_chord = 0.6f, .m_thick = 0.09f}});
        root.addTo(
            tail,
            {.m_along = m_aircraft.pieces(8, 2),
             .m_around = m_aircraft.pieces(8, 2),
             .m_upper = SMALL_SHEETS,
             .m_lower = SMALL_SHEETS,
             .m_closesLast = false});
    }

    /// The point of the deck of the left float, `across` it from 0 at its outer edge to 1.
    [[nodiscard]] Vec3 deckAt(float across, float share, float raised = 0.0f) const {
        const Vec3 edge = m_float.sheer(share);
        const float aside = m_float.aside();
        const float turn = 2.0f * across - 1.0f;
        return {aside - turn * (edge.x - aside), edge.y + DECK_RISE * (1.0f - turn * turn) + raised, edge.z};
    }

    void addDeck(MeshDraft& side, std::array<float, 2> across, std::array<float, 2> along, float raised, Dress dress) {
        constexpr float STEP = 0.02f;
        side.add(
            Sheet{
                evenly(across[0], across[1], m_aircraft.pieces(5, 2)),
                evenly(along[0], along[1], m_aircraft.pieces(26, 6)),
                [&](float column, float row) {
                    const float before = std::max(row - STEP, 0.0f);
                    const float beyond = std::min(row + STEP, 1.0f);
                    const Vec3 ahead = deckAt(column, beyond) - deckAt(column, before);
                    const Vec3 outwards = deckAt(column - STEP, row) - deckAt(column + STEP, row);
                    const Vec3 at = deckAt(column, row, raised);
                    return SheetPoint{at, normalize(cross(ahead, outwards)), {at.z, at.x}};
                }},
            dress);
    }

    void addFloat(MeshDraft& side) {
        const std::size_t along = m_aircraft.pieces(40, 9);
        m_float.addSides(side, {.m_along = along, .m_around = m_aircraft.pieces(8, 3), .m_dress = FLOAT_METAL});
        m_float.addStern(side, m_aircraft.pieces(8, 3), FLOAT_METAL);
        m_float.addStem(side, m_aircraft.pieces(8, 3), FLOAT_METAL);
        addDeck(side, {0.0f, 1.0f}, {0.0f, 1.0f}, 0.0f, FLOAT_METAL);
        addStruts(side);
        if (m_aircraft.m_detail.m_isFar) {
            return;
        }
        addDeck(side, {0.10f, 0.90f}, {0.14f, 0.36f}, 0.004f, WALKWAY);
        addDeck(side, {0.10f, 0.90f}, {0.38f, 0.60f}, 0.004f, WALKWAY);
        addDeck(side, {0.10f, 0.90f}, {0.62f, 0.86f}, 0.004f, WALKWAY);
        const auto cut = [&](float share, float wide, float up, float down) {
            const Vec3 edge = m_float.sheer(std::min(share, 1.0f));
            const float half = (edge.x - m_float.aside()) * wide + 0.014f;
            return PodCut{
                {m_float.aside(), edge.y - 0.06f, m_float.sheer(1.0f).z + (share - 1.0f) * 7.0f}, half, up, down, 2.6f};
        };
        const std::array bumper{
            cut(0.965f, 1.0f, 0.075f, 0.11f), cut(0.985f, 1.0f, 0.078f, 0.12f), cut(1.0045f, 0.9f, 0.070f, 0.10f)};
        Pod(bumper, 0.03f)
            .addTo(
                side,
                {.m_along = m_aircraft.pieces(6, 2),
                 .m_around = m_aircraft.pieces(14, 5),
                 .m_dress = own(0x17181A),
                 .m_firstEnd = own(0x17181A)});
        addWaterRudder(side);
        if (!m_isNear) {
            return;
        }
        for (const float share : {0.30f, 0.87f}) {
            const Vec3 at = deckAt(0.16f, share, 0.0f);
            side.addBox(at + UP * 0.03f, {0.010f, 0.030f, 0.012f}, 0.004f, 1, metal(Metal::ALUMINIUM));
            side.addBox(at + UP * 0.06f, {0.012f, 0.010f, 0.075f}, 0.008f, 1, metal(Metal::ALUMINIUM));
        }
    }

    void addWaterRudder(MeshDraft& side) {
        const Vec3 stern = m_float.sheer(0.0f);
        const Vec3 post{m_float.aside(), stern.y, stern.z - 0.05f};
        side.addBox(post - UP * 0.04f + AHEAD * 0.02f, {0.05f, 0.035f, 0.05f}, 0.008f, 1, metal(Metal::ALUMINIUM));
        addRod(side, post + UP * 0.08f, post - UP * 0.34f, {0.016f, 0.016f}, 8, metal(Metal::ALUMINIUM));
        const Outline blade{
            {0.03f, -0.42f, 0.05f}, {0.02f, 0.0f, 0.02f}, {-0.16f, 0.0f, 0.05f}, {-0.30f, -0.42f, 0.10f}};
        const Outline turned(blade.rbegin(), blade.rend());
        addPlate(
            side, m_aircraft.m_detail, post + LEFT * 0.006f - UP * 0.06f, turned, {}, 0.012f, metal(Metal::ALUMINIUM));
    }

    [[nodiscard]] Vec3 footAt(float station) const {
        const float share = m_float.shareAt(m_aircraft.along(station));
        return deckAt(0.62f, share, -0.01f);
    }

    void addStruts(MeshDraft& side) {
        const auto belly = [&](float station) {
            const float along = m_aircraft.along(station);
            const Vec3 at = m_fuselage.at(-0.155f, along);
            return at + UP * 0.03f - LEFT * 0.02f;
        };
        const Vec3 front = belly(1.95f);
        const Vec3 rear = belly(4.05f);
        const Vec3 first = footAt(1.45f);
        const Vec3 last = footAt(4.35f);
        addStrut(m_aircraft, side, front, first, 0.115f, 0.050f, SMALL_SHEETS);
        addStrut(m_aircraft, side, rear, last, 0.115f, 0.050f, SMALL_SHEETS);
        addStrut(m_aircraft, side, front, last + AHEAD * 0.10f, 0.095f, 0.042f, SMALL_SHEETS);
        if (!m_isNear) {
            return;
        }
        for (const Vec3& foot : {first, last}) {
            side.addBox(foot + UP * 0.022f, {0.07f, 0.020f, 0.12f}, 0.01f, 1, metal(Metal::ALUMINIUM));
        }
        const Vec3 behind = AHEAD * -0.30f;
        addRod(side, rear + behind, last + behind, {0.016f, 0.016f}, 7, SMALL_SHEETS);
        for (const float share : {0.24f, 0.48f, 0.72f}) {
            const Vec3 rung = rear + (last - rear) * share;
            addRod(side, rung, rung + behind, {0.016f, 0.016f}, 7, metal(Metal::ALUMINIUM));
        }
    }

    /// What holds the two floats apart, and the wires that keep them square.
    void addBars() {
        for (const float station : {1.45f, 4.35f}) {
            const Vec3 left = footAt(station) + UP * 0.02f;
            addStrut(m_aircraft, m_body, mirrored(left), left, 0.105f, 0.055f, metal(Metal::ALUMINIUM));
        }
        if (!m_aircraft.m_detail.m_hasRods) {
            return;
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            for (const auto& [high, low] : {std::array{1.95f, 1.45f}, std::array{4.05f, 4.35f}}) {
                const Vec3 from = m_fuselage.at(-0.155f, m_aircraft.along(high)) + UP * 0.02f;
                addRod(side, from, mirrored(footAt(low)) + UP * 0.03f, {0.005f, 0.005f}, 4, metal(Metal::STEEL));
            }
        });
    }

    void addFittings() {
        for (const float station : {2.72f, 3.30f}) {
            addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(station)) + UP * 0.02f, UP, 0.34f);
        }
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 grip = m_fuselage.at(0.19f, m_aircraft.along(5.3f));
            side.addBox(grip, {0.012f, 0.012f, 0.10f}, 0.006f, 1, metal(Metal::ALUMINIUM));
        });
        const Outline locker = m_dress.door(5.55f, 0.24f, 2.02f, 2.50f, 0.05f);
        addJoint(m_aircraft, m_body, m_fuselage, locker, 0.013f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(locker), 0.013f);
    }

    void addLights() {
        const Wing& wing = *m_plan.m_wing;
        const Vec3 tip = wing.middleAt(1.0f, 0.35f);
        addSignal(m_aircraft, m_aircraft[Part::WING_LEFT], tip, LEFT, 0.030f, Signal::RED);
        addSignal(
            m_aircraft, m_aircraft[Part::WING_RIGHT], tip * Vec3{-1.0f, 1.0f, 1.0f}, -LEFT, 0.030f, Signal::GREEN);
        const Vec3 crown = m_plan.m_fin.middleAt(1.0f, 0.4f);
        addSignal(m_aircraft, m_aircraft[Part::TAIL], crown + UP * 0.004f, UP, 0.045f, Signal::RED_FLASH);
        const Vec3 end{0.0f, m_fuselage.lines().m_tail.m_height, m_fuselage.lines().m_tail.m_along};
        addSignal(m_aircraft, m_body, end, -AHEAD, 0.024f, Signal::WHITE);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    const BoatHull& m_float;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
};

}  // namespace

void addFloatplane(AircraftDraft& aircraft) {
    Floatplane(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
