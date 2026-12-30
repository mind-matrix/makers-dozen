#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "AircraftBodies.h"
#include "AircraftCabin.h"
#include "Pod.h"
#include "RotorHead.h"
#include "Seat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float NOSE_ENDS = 0.95f;
constexpr float CABIN_ENDS = 3.90f;
constexpr float SKID_RADIUS = 0.038f;
constexpr Dress SKID_PAINT = own(0x2B2E31);
constexpr Dress TIP_RED = own(0xB3202A);

/// Builds a helicopter that stands on skids.
class LightHelicopter final {
public:
    explicit LightHelicopter(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_body(aircraft[Part::BODY]),
            m_isNear(aircraft.m_detail.m_hasMarks),
            m_isShrouded(aircraft.m_recipe.m_tailRotor == TailRotor::SHROUDED) {
    }

    void build() {
        addNose();
        addMiddle();
        addTailBoom();
        addCowling();
        addTail();
        addRotors();
        addSkids();
        if (m_isNear) {
            addFittings();
        }
        addLights();
    }

private:
    [[nodiscard]] Corner corner(float station, float height, float round = 0.0f) const {
        return m_fuselage.corner(m_aircraft.along(station), height + m_plan.m_stations.m_lift, round);
    }

    [[nodiscard]] Corner aside(float station, float across) const {
        return m_fuselage.cornerAside(m_aircraft.along(station), across, 0.0f);
    }

    /// How far around the fuselage the lower edge of the windscreen is, in turns.
    [[nodiscard]] float sillAt() const {
        return m_fuselage.aroundAt(m_aircraft.along(NOSE_ENDS), 1.17f + m_plan.m_stations.m_lift);
    }

    void addNose() {
        const float sill = sillAt();
        FuselageMesh mesh{
            .m_first = m_aircraft.along(NOSE_ENDS),
            .m_last = m_fuselage.lines().m_nose.m_along,
            .m_from = -0.5f - sill,
            .m_to = sill,
            .m_along = m_aircraft.pieces(14, 3),
            .m_around = m_aircraft.pieces(26, 5),
            .m_dress = {Finish::PAINT}};
        MeshDraft lower;
        m_fuselage.addTo(lower, mesh);
        m_body.append(lower);
        const bool isSeenInto = m_aircraft.m_detail.m_hasInterior;
        if (isSeenInto) {
            m_body.append(turnedOver(lower, own(0x3B3E42), 0.01f));
        }
        mesh.m_from = sill;
        mesh.m_to = 0.5f - sill;
        mesh.m_dress = {isSeenInto ? Finish::GLASS : Finish::DARK_GLASS};
        mesh.m_proud = -0.004f;
        m_fuselage.addTo(isSeenInto ? m_aircraft.glass(Part::BODY) : m_body, mesh);
        if (m_aircraft.m_detail.m_isFar) {
            return;
        }
        mesh.m_proud = 0.006f;
        mesh.m_dress = {Finish::PAINT};
        mesh.m_from = 0.2455f;
        mesh.m_to = 0.2545f;
        mesh.m_around = 1;
        mesh.m_last -= 0.02f;
        m_fuselage.addTo(m_body, mesh);
        mesh.m_first = m_aircraft.along(1.88f);
        mesh.m_last = m_aircraft.along(NOSE_ENDS);
        m_fuselage.addTo(m_body, mesh);
        for (const float side : {sill, 0.5f - sill}) {
            m_fuselage.addTo(
                m_body,
                {.m_first = m_aircraft.along(NOSE_ENDS) - 0.02f,
                 .m_last = m_fuselage.lines().m_nose.m_along,
                 .m_from = side - 0.004f,
                 .m_to = side + 0.004f,
                 .m_along = m_aircraft.pieces(14, 4),
                 .m_around = 1,
                 .m_dress = own(0x2A2D30),
                 .m_proud = 0.004f});
        }
    }

    void addMiddle() {
        const float rear = m_aircraft.along(CABIN_ENDS);
        const float quarter = 0.25f * m_fuselage.girth();
        const Corner sill{m_aircraft.along(NOSE_ENDS), sillAt() * m_fuselage.girth(), 0.0f};
        const Corner foot = corner(1.18f, 1.22f);
        const Corner shoulder = corner(1.62f, 2.02f, 0.06f);
        const Corner brow = aside(1.84f, 0.42f);
        const Corner crown{m_aircraft.along(1.88f), quarter, 0.0f};
        CabinPlan cabin{
            .m_skin =
                {{rear, -quarter, 0.0f},
                 {sill.m_along, -quarter, 0.0f},
                 sill,
                 foot,
                 shoulder,
                 brow,
                 crown,
                 {rear, quarter, 0.0f}},
            .m_windscreen = {foot, sill, {sill.m_along, quarter, 0.0f}, crown, brow, shoulder},
            .m_rear = rear,
            .m_front = m_aircraft.along(0.42f),
            .m_floor = m_plan.m_floor,
            .m_dress = SMALL_SHEETS};
        addCabin(m_aircraft, m_fuselage, cabin);
        if (!m_aircraft.m_detail.m_hasInterior) {
            return;
        }
        addFlightDeck(
            m_aircraft,
            {.m_board = m_aircraft.at(0.0f, 1.24f, 0.86f),
             .m_halfWide = 0.40f,
             .m_halfHigh = 0.17f,
             .m_floor = m_plan.m_floor,
             .m_hasLevers = true});
        addCabinSeat(
            m_aircraft,
            {.m_hips = m_aircraft.at(0.0f, 1.10f, 3.28f),
             .m_halfWide = 0.70f,
             .m_lean = 0.16f,
             .m_headRests = 3,
             .m_floor = m_plan.m_floor});
    }

    void addTailBoom() {
        const float joint = m_aircraft.along(5.55f);
        const std::size_t around = m_aircraft.piecesAround();
        m_fuselage.addTo(
            m_body,
            {.m_first = joint,
             .m_last = m_aircraft.along(CABIN_ENDS),
             .m_along = m_aircraft.pieces(12, 3),
             .m_around = around,
             .m_dress = SMALL_SHEETS});
        const float end = m_isShrouded ? m_aircraft.along(9.52f) : m_fuselage.lines().m_tail.m_along;
        m_fuselage.addTo(
            m_body,
            {.m_first = end,
             .m_last = joint,
             .m_along = m_aircraft.pieces(12, 3),
             .m_around = m_aircraft.pieces(24, 5),
             .m_dress = SMALL_SHEETS});
    }

    /// The engine under its cover on the roof, with the intakes at its sides and the exhaust behind.
    void addCowling() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const Fuselage cowling(
            {.m_halfWidth =
                 {{along(5.70f), 0.16f},
                  {along(4.90f), 0.36f},
                  {along(3.90f), 0.52f},
                  {along(2.90f), 0.54f},
                  {along(2.20f), 0.44f},
                  {along(1.75f), 0.26f}},
             .m_top =
                 {{along(5.70f), 2.26f + lift},
                  {along(4.90f), 2.62f + lift},
                  {along(3.90f), 2.90f + lift},
                  {along(3.00f), 2.96f + lift},
                  {along(2.30f), 2.78f + lift},
                  {along(1.75f), 2.42f + lift}},
             .m_waist = {{along(5.70f), 2.02f + lift}, {along(3.0f), 2.26f + lift}, {along(1.75f), 2.22f + lift}},
             .m_foot = {{along(3.0f), 1.9f + lift}},
             .m_upper = {{0.0f, 2.7f}},
             .m_tail = {along(5.70f), 2.12f + lift, 0.5f},
             .m_nose = {along(1.75f), 2.30f + lift, 0.4f}});
        const float middle = along(3.1f);
        const float roof = cowling.at(0.25f, m_plan.m_frame.m_aircraft.m_rotor.z).y;
        FuselageMesh mesh{
            .m_first = along(5.70f),
            .m_last = middle,
            .m_from = -0.02f,
            .m_to = 0.52f,
            .m_along = m_aircraft.pieces(14, 4),
            .m_around = m_aircraft.pieces(24, 6),
            .m_dress = SMALL_SHEETS};
        cowling.addTo(m_body, mesh);
        mesh.m_first = middle;
        mesh.m_last = along(1.75f);
        cowling.addTo(m_body, mesh);

        const std::array pipe{
            LathePoint{0.0f, -0.10f, 0.1f},
            LathePoint{0.135f, -0.10f, 0.15f},
            LathePoint{0.142f, 0.30f, 0.5f},
            LathePoint{0.158f, 0.30f},
            LathePoint{0.165f, -0.35f}};
        m_body.addLathe(
            m_aircraft.at(0.0f, 2.70f, 4.98f),
            normalize(Vec3{0.0f, 0.30f, -1.0f}),
            pipe,
            m_aircraft.pieces(24, 7),
            metal(Metal::SCORCHED));
        if (!m_aircraft.m_detail.m_isFar) {
            FuselageDress dress(m_aircraft, m_body, cowling);
            const Outline intake = dress.door(3.05f, 0.24f, 2.48f, 2.76f, 0.06f);
            const Outline vent = dress.door(3.98f, 0.20f, 2.44f, 2.62f, 0.04f);
            for (const Outline& outline : {intake, dress.other(intake), vent, dress.other(vent)}) {
                addPatch(m_aircraft, m_body, cowling, outline, {Finish::GRILLE, RADIATOR_CORE}, 0.005f);
                addJoint(m_aircraft, m_body, cowling, drawnIn(outline, -0.014f), 0.014f, 0.006f);
            }
            const Outline cover = dress.door(3.55f, 0.88f, 2.40f, 2.80f, 0.05f);
            addJoint(m_aircraft, m_body, cowling, cover, 0.012f);
            addJoint(m_aircraft, m_body, cowling, dress.other(cover), 0.012f);
        }
        const AircraftMeasures& measures = m_plan.m_frame.m_aircraft;
        addRotorHead(
            m_aircraft,
            {.m_middle = measures.m_rotor,
             .m_reach = 0.46f,
             .m_blades = countOf(m_aircraft.m_recipe.m_blades),
             .m_roof = roof});
    }

    void addTail() {
        const Wing& fin = m_plan.m_fin;
        const WingBuild plain{
            .m_part = Part::TAIL, .m_upper = {Finish::PAINT}, .m_lower = {Finish::PAINT}, .m_along = 6};
        WingBuild upper = plain;
        const Vec3& rotor = m_plan.m_frame.m_aircraft.m_tailRotor;
        if (m_isShrouded) {
            const float top = rotor.y + 0.60f;
            const float low = fin.middleAt(0.0f, 0.5f).y;
            upper.m_first = std::clamp((top - low) / (fin.middleAt(1.0f, 0.5f).y - low), 0.0f, 0.8f);
            addShroud(m_aircraft, rotor, m_plan.m_frame.m_aircraft.m_tailRotorRadius, 0.17f, {Finish::PAINT});
        }
        addWing(m_aircraft, fin, upper, false);
        addWing(m_aircraft, m_plan.m_tailplane, plain, true);
        const Vec3 tip = m_plan.m_tailplane.middleAt(1.0f, 0.0f);
        const Wing plate(
            {{.m_front = tip + Vec3{-0.02f, -0.30f, -0.10f}, .m_chord = 0.42f, .m_thick = 0.08f},
             {.m_front = tip + Vec3{0.0f, 0.0f, 0.05f}, .m_chord = 0.60f, .m_thick = 0.08f},
             {.m_front = tip + Vec3{-0.03f, 0.42f, -0.16f}, .m_chord = 0.42f, .m_thick = 0.08f}});
        WingBuild ends = plain;
        ends.m_upper = ends.m_lower = {Finish::CARGO};
        addWing(m_aircraft, plate, ends, true);
        MeshDraft closing;
        plate.addTo(
            closing,
            {.m_last = 0.02f,
             .m_along = 1,
             .m_around = m_aircraft.pieces(8, 2),
             .m_upper = {Finish::CARGO},
             .m_lower = {Finish::CARGO},
             .m_closesFirst = true,
             .m_closesLast = false});
        m_aircraft[Part::TAIL].append(closing);
        m_aircraft[Part::TAIL].appendMirrored(closing);
        if (!m_isShrouded) {
            const float boom = m_fuselage.at(-0.25f, m_aircraft.along(9.50f)).y + 0.08f;
            const Wing ventral(
                {{.m_front = {0.0f, boom, m_aircraft.along(9.50f)}, .m_chord = 0.80f, .m_thick = 0.13f},
                 {.m_front = {0.0f, boom - 0.61f, m_aircraft.along(9.98f)}, .m_chord = 0.44f, .m_thick = 0.12f}});
            addWing(m_aircraft, ventral, plain, false);
        }
        if (m_isNear) {
            const float under =
                m_isShrouded ? rotor.y - 0.68f : m_fuselage.at(-0.25f, m_aircraft.along(9.50f)).y - 0.49f;
            const std::vector<Vec3> guard = smoothLine(
                {{0.0f, under, m_aircraft.along(10.15f)},
                 {0.0f, under - 0.14f, m_aircraft.along(10.35f)},
                 {0.0f, under - 0.12f, m_aircraft.along(10.62f)}},
                4);
            m_aircraft[Part::TAIL].addTube(guard, 0.014f, 6, SKID_PAINT);
        }
    }

    void addRotors() {
        const AircraftMeasures& measures = m_plan.m_frame.m_aircraft;
        const float radius = measures.m_rotorRadius;
        addBlades(
            m_aircraft,
            {.m_part = Part::ROTOR_BLADES,
             .m_middle = measures.m_rotor,
             .m_axis = -UP,
             .m_radius = radius,
             .m_count = countOf(m_aircraft.m_recipe.m_blades),
             .m_cuts =
                 {{0.42f / radius, 0.12f, 0.30f, 0.14f},
                  {0.75f / radius, 0.20f, 0.18f, 0.14f, 0.0f, 0.008f},
                  {1.05f / radius, 0.35f, 0.11f, 0.13f, 0.0f, 0.015f},
                  {0.45f, 0.35f, 0.11f, 0.10f, 0.0f, 0.065f},
                  {0.75f, 0.35f, 0.11f, 0.07f, 0.0f, 0.145f},
                  {0.97f, 0.35f, 0.11f, 0.04f, 0.0f, 0.225f},
                  {1.00f, 0.24f, 0.10f, 0.04f, 0.05f, 0.235f}},
             .m_dress = own(0x2C2F32),
             .m_tip = 0.045f});
        const Vec3& tail = measures.m_tailRotor;
        const std::size_t count = m_isShrouded ? 10 : 2;
        if (m_isShrouded) {
            MeshDraft& hub = m_aircraft[Part::TAIL_ROTOR];
            addRod(
                hub, tail - LEFT * 0.05f, tail + LEFT * 0.03f, {0.13f, 0.13f}, m_aircraft.pieces(20, 6), own(0x55595C));
        } else {
            addTailHead(m_aircraft, tail, {0.01f, tail.y, tail.z}, 0.16f, count);
        }
        const float across = measures.m_tailRotorRadius;
        addBlades(
            m_aircraft,
            {.m_part = Part::TAIL_ROTOR,
             .m_middle = tail,
             .m_axis = LEFT,
             .m_radius = across,
             .m_count = count,
             .m_cuts =
                 m_isShrouded
                     ? std::vector<
                           BladeCut>{{0.22f, 0.07f, 0.16f, 0.50f}, {0.60f, 0.08f, 0.12f, 0.36f}, {0.99f, 0.08f, 0.10f, 0.26f}}
                     : std::vector<
                           BladeCut>{{0.12f, 0.10f, 0.25f, 0.20f}, {0.28f, 0.185f, 0.12f, 0.16f}, {0.98f, 0.185f, 0.11f, 0.08f}, {1.00f, 0.15f, 0.10f, 0.08f}},
             .m_dress = m_isShrouded ? own(0x55595C) : own(0xDADCDD),
             .m_tip = m_isShrouded ? 0.0f : 0.22f,
             .m_tipDress = TIP_RED});
    }

    void addSkids() {
        const std::array<Vec3, 2>& ends = m_plan.m_frame.m_aircraft.m_skid;
        const float across = ends[0].x;
        const float rear = ends[0].z;
        const float front = ends[1].z;
        const std::size_t sides = m_aircraft.pieces(12, 3);
        const std::size_t steps = m_aircraft.m_detail.m_isFar ? 1 : m_aircraft.pieces(6, 2);
        const float low = SKID_RADIUS;
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::vector<Vec3> tube = smoothLine(
                {{across, low, rear},
                 {across, low, 0.5f * (rear + front)},
                 {across, low, front - 0.28f},
                 {across, low + 0.05f, front},
                 {across - 0.03f, low + 0.24f, front + 0.30f}},
                steps);
            side.addTube(tube, SKID_RADIUS, sides, SKID_PAINT);
            if (m_isNear) {
                const float step = m_aircraft.along(2.35f);
                for (const float along : {step + 0.95f, step - 0.95f}) {
                    addRod(
                        side,
                        {across, low, along},
                        {across - 0.05f, low + 0.17f, along},
                        {0.014f, 0.014f},
                        6,
                        SKID_PAINT);
                }
                side.addBox({across - 0.05f, low + 0.18f, step}, {0.055f, 0.012f, 1.02f}, 0.008f, 1, SKID_PAINT);
            }
        });
        for (const float station : {1.42f, 3.42f}) {
            const float along = m_aircraft.along(station);
            const float belly = m_fuselage.at(-0.25f, along).y;
            const std::vector<Vec3> arch = smoothLine(
                {{across, low, along},
                 {across - 0.10f, 0.42f * belly, along},
                 {0.62f, 0.90f * belly, along},
                 {0.36f, belly - 0.01f, along},
                 {-0.36f, belly - 0.01f, along},
                 {-0.62f, 0.90f * belly, along},
                 {-across + 0.10f, 0.42f * belly, along},
                 {-across, low, along}},
                steps);
            m_body.addTube(arch, 0.034f, sides, SKID_PAINT);
            if (m_isNear) {
                for (const float side : {-0.36f, 0.36f}) {
                    m_body.addBox({side, belly - 0.01f, along}, {0.04f, 0.05f, 0.055f}, 0.01f, 1, SKID_PAINT);
                }
            }
        }
    }

    void addFittings() {
        const float belly = m_aircraft.along(1.05f);
        const Vec3 lamp = m_fuselage.at(-0.25f, belly) - UP * 0.10f;
        const std::array ball{
            LathePoint{0.0f, -0.105f},
            LathePoint{0.075f, -0.075f},
            LathePoint{0.105f, 0.0f},
            LathePoint{0.090f, 0.055f},
            LathePoint{0.082f, 0.060f}};
        const std::array glass{LathePoint{0.082f, 0.060f}, LathePoint{0.0f, 0.072f}};
        const Vec3 way = normalize(Vec3{0.0f, -0.30f, 1.0f});
        m_body.addSmoothLathe(lamp, way, ball, m_aircraft.pieces(20, 6), own(0x33363A));
        m_body.addSmoothLathe(lamp, way, glass, m_aircraft.pieces(20, 6), signal(Signal::LANDING));
        addRod(m_body, lamp, lamp + UP * 0.12f, {0.030f, 0.036f}, 8, own(0x33363A));
        const auto addCutter = [&](float around, float station, float up) {
            const Vec3 foot = m_fuselage.at(around, m_aircraft.along(station)) - UP * (0.02f * up);
            const Wing blade(
                {{.m_front = foot, .m_chord = 0.22f, .m_thick = 0.05f},
                 {.m_front = foot + Vec3{0.0f, 0.26f * up, 0.20f}, .m_chord = 0.07f, .m_thick = 0.08f}});
            blade.addTo(m_body, {.m_along = 1, .m_around = 3, .m_upper = SKID_PAINT, .m_lower = SKID_PAINT});
        };
        addCutter(0.25f, 1.90f, 1.0f);
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(6.6f)), UP, 0.13f);
        addAerial(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(4.3f)), -UP, 0.20f);
        addRod(
            m_body,
            m_fuselage.at(0.25f, m_aircraft.along(5.95f)),
            m_fuselage.at(0.25f, m_aircraft.along(6.75f)) + UP * 0.55f,
            {0.008f, 0.003f},
            5,
            SKID_PAINT);
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 foot = m_fuselage.at(0.25f - side * 0.012f, m_aircraft.along(1.02f));
            const Vec3 tip = m_fuselage.at(0.25f - side * 0.050f, m_aircraft.along(1.52f));
            addRod(m_body, foot + UP * 0.02f, tip + UP * 0.02f, {0.009f, 0.006f}, 5, {Finish::TRIM});
        }
    }

    void addLights() {
        MeshDraft& tail = m_aircraft[Part::TAIL];
        const Vec3 crown = m_plan.m_fin.middleAt(1.0f, 0.40f);
        addSignal(m_aircraft, tail, crown + UP * 0.008f, UP, 0.045f, Signal::RED_FLASH);
        addSignal(m_aircraft, tail, m_plan.m_fin.middleAt(0.80f, 1.0f) - AHEAD * 0.005f, -AHEAD, 0.024f, Signal::WHITE);
        const Vec3 tip = m_plan.m_tailplane.middleAt(1.0f, 0.4f) + LEFT * 0.030f;
        addSignal(m_aircraft, tail, tip, LEFT, 0.028f, Signal::RED);
        addSignal(m_aircraft, tail, tip * Vec3{-1.0f, 1.0f, 1.0f}, -LEFT, 0.028f, Signal::GREEN);
        addSignal(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(2.6f)), -UP, 0.045f, Signal::WHITE_FLASH);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    MeshDraft& m_body;
    bool m_isNear = true;
    bool m_isShrouded = false;
};

}  // namespace

void addLightHelicopter(AircraftDraft& aircraft) {
    LightHelicopter(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
