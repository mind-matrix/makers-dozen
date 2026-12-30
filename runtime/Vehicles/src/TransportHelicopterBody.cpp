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
constexpr float NOSE_ENDS = 0.62f;
constexpr float CABIN_ENDS = 6.45f;
constexpr Dress DARK_METAL = own(0x2E3134);
constexpr Dress TIP_RED = own(0xB3202A);

/// Builds a large helicopter on wheels, with an engine at each side of its roof.
class TransportHelicopter final {
public:
    explicit TransportHelicopter(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks),
            m_isShrouded(aircraft.m_recipe.m_tailRotor == TailRotor::SHROUDED) {
    }

    void build() {
        addNose();
        addMiddle();
        addRear();
        addDeck();
        addEngines();
        addTail();
        addRotors();
        addUndercarriage();
        if (m_isNear) {
            addFittings();
        }
        addLights();
    }

private:
    void addNose() {
        MeshDraft nose;
        m_fuselage.addTo(
            nose,
            {.m_first = m_aircraft.along(NOSE_ENDS),
             .m_last = m_fuselage.lines().m_nose.m_along,
             .m_along = m_aircraft.pieces(12, 4),
             .m_around = m_aircraft.piecesAround(),
             .m_dress = SMALL_SHEETS});
        m_body.append(nose);
        if (m_aircraft.m_detail.m_hasInterior) {
            m_body.append(turnedOver(nose, DARK_METAL));
        }
    }

    void addMiddle() {
        const float rear = m_aircraft.along(CABIN_ENDS);
        const float front = m_aircraft.along(NOSE_ENDS);
        const float quarter = 0.25f * m_fuselage.girth();
        const CabinPlan cabin{
            .m_skin = {{rear, -quarter, 0.0f}, {front, -quarter, 0.0f}, {front, quarter, 0.0f}, {rear, quarter, 0.0f}},
            .m_panes =
                {{m_dress.corner(1.76f, 1.86f, 0.08f),
                  m_dress.cornerAside(1.20f, 0.60f, 0.10f),
                  m_dress.cornerAside(1.02f, 0.035f, 0.03f),
                  m_dress.cornerAside(2.40f, 0.035f, 0.03f),
                  m_dress.corner(2.42f, 2.40f, 0.10f)},
                 {m_dress.corner(1.46f, 0.92f, 0.14f),
                  m_dress.corner(0.78f, 1.02f, 0.10f),
                  m_dress.corner(0.80f, 1.34f, 0.10f),
                  m_dress.corner(1.48f, 1.36f, 0.12f)},
                 m_dress.door(3.42f, 0.155f, 1.46f, 2.26f, 0.15f),
                 m_dress.door(3.88f, 0.155f, 1.46f, 2.26f, 0.15f)},
            .m_rear = rear,
            .m_front = m_aircraft.along(0.80f),
            .m_floor = m_plan.m_floor,
            .m_inside = own(0x7E8488)};
        addCabin(m_aircraft, m_fuselage, cabin);
        if (!m_aircraft.m_detail.m_hasInterior) {
            return;
        }
        addFlightDeck(
            m_aircraft,
            {.m_board = m_aircraft.at(0.0f, 1.56f, 1.72f),
             .m_halfWide = 0.62f,
             .m_halfHigh = 0.20f,
             .m_screens = 4,
             .m_floor = m_plan.m_floor,
             .m_hasLevers = true});
        for (const float station : {4.55f, 6.10f}) {
            for (const float side : {-0.52f, 0.52f}) {
                addCabinSeat(
                    m_aircraft,
                    {.m_hips = m_aircraft.at(side, 1.28f, station),
                     .m_halfWide = 0.46f,
                     .m_lean = 0.12f,
                     .m_bolster = 0.01f,
                     .m_headRests = 2,
                     .m_floor = m_plan.m_floor});
            }
        }
    }

    void addRear() {
        const float joint = m_aircraft.along(10.6f);
        m_fuselage.addTo(
            m_body,
            {.m_first = joint,
             .m_last = m_aircraft.along(CABIN_ENDS),
             .m_along = m_aircraft.pieces(16, 4),
             .m_around = m_aircraft.piecesAround(),
             .m_dress = SMALL_SHEETS});
        m_fuselage.addTo(
            m_body,
            {.m_first = m_fuselage.lines().m_tail.m_along,
             .m_last = joint,
             .m_along = m_aircraft.pieces(14, 3),
             .m_around = m_aircraft.pieces(28, 6),
             .m_dress = SMALL_SHEETS});
    }

    /// The covers over the gears on the roof, which the engines are fixed to.
    void addDeck() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const Fuselage deck(
            {.m_halfWidth =
                 {{along(10.4f), 0.22f},
                  {along(9.0f), 0.44f},
                  {along(7.6f), 0.66f},
                  {along(5.6f), 0.72f},
                  {along(4.0f), 0.64f},
                  {along(2.9f), 0.50f},
                  {along(2.35f), 0.36f}},
             .m_top =
                 {{along(10.4f), 2.58f + lift},
                  {along(9.0f), 2.88f + lift},
                  {along(7.8f), 3.20f + lift},
                  {along(6.0f), 3.36f + lift},
                  {along(4.8f), 3.32f + lift},
                  {along(3.5f), 3.08f + lift},
                  {along(2.35f), 2.62f + lift}},
             .m_waist = {{along(10.4f), 2.36f + lift}, {along(6.0f), 2.62f + lift}, {along(2.35f), 2.44f + lift}},
             .m_foot = {{along(6.0f), 2.2f + lift}},
             .m_upper = {{0.0f, 3.0f}},
             .m_tail = {along(10.4f), 2.44f + lift, 0.8f},
             .m_nose = {along(2.35f), 2.50f + lift, 0.4f}});
        const float middle = along(5.6f);
        FuselageMesh mesh{
            .m_first = along(10.4f),
            .m_last = middle,
            .m_from = -0.03f,
            .m_to = 0.53f,
            .m_along = m_aircraft.pieces(16, 3),
            .m_around = m_aircraft.pieces(26, 5),
            .m_dress = SMALL_SHEETS};
        deck.addTo(m_body, mesh);
        mesh.m_first = middle;
        mesh.m_last = along(2.35f);
        deck.addTo(m_body, mesh);
        const AircraftMeasures& measures = m_plan.m_frame.m_aircraft;
        addRotorHead(
            m_aircraft,
            {.m_middle = measures.m_rotor,
             .m_reach = 0.86f,
             .m_blades = countOf(m_aircraft.m_recipe.m_blades),
             .m_roof = deck.at(0.25f, measures.m_rotor.z).y,
             .m_mast = 0.115f,
             .m_hasCap = m_isShrouded});
        if (m_isNear) {
            FuselageDress dress(m_aircraft, m_body, deck);
            for (const float station : {3.75f, 7.55f}) {
                const Outline cover = dress.door(station, 0.55f, 2.66f, 2.98f, 0.05f);
                addJoint(m_aircraft, m_body, deck, cover, 0.014f);
                addJoint(m_aircraft, m_body, deck, dress.other(cover), 0.014f);
            }
            for (const float station : {8.05f, 8.35f, 8.65f}) {
                addPatch(m_aircraft, m_body, deck, dress.door(station, 0.10f, 2.55f, 2.78f, 0.03f), DARK_ROOM, 0.004f);
            }
        }
    }

    void addEngines() {
        const Vec3& inlet = m_plan.m_engine;
        const auto cut = [&](float back, float in, float wide, float high, float up = 0.0f) {
            return PodCut{inlet + Vec3{-in, up, -back}, wide, high, high, 2.3f};
        };
        const std::array cuts{
            cut(3.05f, -0.06f, 0.20f, 0.25f, -0.02f),
            cut(2.45f, 0.02f, 0.27f, 0.31f),
            cut(1.40f, 0.02f, 0.33f, 0.36f),
            cut(0.60f, 0.0f, 0.34f, 0.36f),
            cut(0.18f, 0.0f, 0.31f, 0.33f),
            cut(0.0f, 0.0f, 0.27f, 0.29f)};
        const Pod pod(cuts, 0.004f);
        MeshDraft left;
        const std::size_t around = m_aircraft.pieces(28, 6);
        pod.addTo(
            left,
            {.m_along = m_aircraft.pieces(16, 4),
             .m_around = around,
             .m_dress = {Finish::CALIPER},
             .m_firstEnd = metal(Metal::SCORCHED)});
        const std::array lip{
            LathePoint{0.290f, -0.03f},
            LathePoint{0.285f, 0.025f},
            LathePoint{0.265f, 0.040f},
            LathePoint{0.246f, 0.018f}};
        left.addSmoothLathe(inlet, AHEAD, lip, around, metal(Metal::ALUMINIUM));
        const std::array dark{LathePoint{0.248f, 0.018f, 0.25f}, LathePoint{0.0f, 0.018f, 0.12f}};
        left.addLathe(inlet, AHEAD, dark, around, DARK_ROOM);
        const std::array bullet{
            LathePoint{0.165f, 0.0f}, LathePoint{0.158f, 0.09f}, LathePoint{0.10f, 0.20f}, LathePoint{0.0f, 0.25f}};
        left.addSmoothLathe(inlet, AHEAD, bullet, m_aircraft.pieces(20, 6), {Finish::CALIPER});
        const Vec3 exhaust = inlet + Vec3{0.05f, -0.02f, -2.92f};
        const std::array pipe{
            LathePoint{0.0f, 0.12f, 0.1f},
            LathePoint{0.215f, 0.12f, 0.15f},
            LathePoint{0.225f, 0.46f, 0.5f},
            LathePoint{0.245f, 0.46f},
            LathePoint{0.255f, -0.10f}};
        left.addLathe(
            exhaust, normalize(Vec3{0.62f, 0.10f, -1.0f}), pipe, m_aircraft.pieces(24, 7), metal(Metal::SCORCHED));
        if (m_isNear) {
            for (const float place : {0.42f, 0.74f}) {
                pod.addPatch(left, {0.0f, place, 0.20f, 0.0035f, 14.0f}, 40, 0.004f, own(0x3A3E42));
            }
        }
        addBothSides(m_body, [&](MeshDraft& side) { side.append(left); });
    }

    void addTail() {
        const Wing& fin = m_plan.m_fin;
        const WingBuild plain{.m_part = Part::TAIL, .m_upper = SMALL_SHEETS, .m_lower = SMALL_SHEETS, .m_along = 10};
        const AircraftMeasures& measures = m_plan.m_frame.m_aircraft;
        const Vec3& rotor = measures.m_tailRotor;
        MeshDraft& tail = m_aircraft[Part::TAIL];
        if (m_isShrouded) {
            const float reach = 1.30f * measures.m_tailRotorRadius;
            const float low = fin.middleAt(0.0f, 0.5f).y;
            const float high = fin.middleAt(1.0f, 0.5f).y - low;
            WingBuild lower = plain;
            lower.m_last = std::max((rotor.y - reach - low) / high, 0.05f);
            WingBuild upper = plain;
            upper.m_first = std::min((rotor.y + reach - low) / high, 0.92f);
            addWing(m_aircraft, fin, lower, false);
            addWing(m_aircraft, fin, upper, false);
            addShroud(m_aircraft, rotor, measures.m_tailRotorRadius, 0.20f, {Finish::PAINT});
        } else {
            addWing(m_aircraft, fin, plain, false);
            const std::array gears{
                PodCut{{-0.06f, rotor.y, rotor.z - 0.42f}, 0.05f, 0.06f, 0.06f},
                PodCut{{-0.08f, rotor.y, rotor.z - 0.20f}, 0.16f, 0.17f, 0.17f},
                PodCut{{-0.08f, rotor.y, rotor.z + 0.12f}, 0.17f, 0.18f, 0.18f},
                PodCut{{-0.04f, rotor.y, rotor.z + 0.48f}, 0.06f, 0.08f, 0.08f}};
            Pod(gears, 0.03f)
                .addTo(
                    tail,
                    {.m_along = m_aircraft.pieces(8, 3),
                     .m_around = m_aircraft.pieces(16, 5),
                     .m_dress = {Finish::PAINT}});
        }
        WingBuild plane = plain;
        plane.m_upper = plane.m_lower = {Finish::CARGO, 2};
        addWing(m_aircraft, m_plan.m_tailplane, plane, true);
        const Vec3 root = m_plan.m_tailplane.middleAt(0.0f, 0.45f);
        addRod(
            tail,
            {-root.x - 0.05f, root.y, root.z},
            {root.x + 0.05f, root.y, root.z},
            {0.085f, 0.085f},
            m_aircraft.pieces(12, 4),
            SMALL_SHEETS);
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
                 {{0.80f / radius, 0.18f, 0.28f, 0.16f},
                  {1.30f / radius, 0.34f, 0.16f, 0.16f, 0.0f, 0.02f},
                  {1.65f / radius, 0.53f, 0.11f, 0.15f, 0.0f, 0.03f},
                  {0.45f, 0.53f, 0.10f, 0.11f, 0.0f, 0.12f},
                  {0.72f, 0.53f, 0.10f, 0.07f, 0.0f, 0.27f},
                  {0.93f, 0.53f, 0.095f, 0.03f, 0.0f, 0.43f},
                  {1.00f, 0.42f, 0.09f, 0.02f, 0.24f, 0.49f}},
             .m_dress = own(0x26282A),
             .m_tip = 0.025f});
        const Vec3& tail = measures.m_tailRotor;
        const float across = measures.m_tailRotorRadius;
        const std::size_t count = m_isShrouded ? 11 : 4;
        if (m_isShrouded) {
            addRod(
                m_aircraft[Part::TAIL_ROTOR],
                tail - LEFT * 0.06f,
                tail + LEFT * 0.04f,
                {0.18f, 0.18f},
                m_aircraft.pieces(20, 6),
                own(0x55595C));
        } else {
            addTailHead(m_aircraft, tail, {-0.10f, tail.y, tail.z}, 0.30f, count);
        }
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
                           BladeCut>{{0.22f, 0.10f, 0.16f, 0.50f}, {0.60f, 0.11f, 0.12f, 0.36f}, {0.99f, 0.11f, 0.10f, 0.26f}}
                     : std::vector<
                           BladeCut>{{0.12f, 0.13f, 0.25f, 0.24f}, {0.26f, 0.25f, 0.12f, 0.20f}, {0.98f, 0.25f, 0.11f, 0.09f}, {1.00f, 0.20f, 0.10f, 0.09f}},
             .m_dress = m_isShrouded ? own(0x55595C) : own(0x3A3D40),
             .m_tip = m_isShrouded ? 0.0f : 0.14f,
             .m_tipDress = TIP_RED});
    }

    void addUndercarriage() {
        const VehicleFrame& frame = m_plan.m_frame;
        const Axle& axle = frame.m_axles[0];
        const std::size_t sides = m_aircraft.pieces(12, 4);
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 hub{axle.m_across - 0.5f * axle.m_tyreWidth - 0.02f, axle.m_wheelRadius, axle.m_along};
            const Vec3& hinge = m_plan.m_mainLeg.m_hinge;
            const std::array stub{
                PodCut{hinge + Vec3{-0.26f, -0.02f, -0.62f}, 0.10f, 0.07f, 0.07f, 2.6f},
                PodCut{hinge + Vec3{-0.02f, -0.02f, -0.20f}, 0.20f, 0.13f, 0.12f, 2.6f},
                PodCut{hinge + Vec3{0.02f, 0.0f, 0.24f}, 0.20f, 0.13f, 0.13f, 2.6f},
                PodCut{hinge + Vec3{-0.12f, 0.02f, 0.66f}, 0.06f, 0.05f, 0.05f, 2.4f}};
            Pod(stub, 0.03f)
                .addTo(
                    side,
                    {.m_along = m_aircraft.pieces(12, 4),
                     .m_around = m_aircraft.pieces(16, 5),
                     .m_dress = SMALL_SHEETS});
            addRod(side, hinge + Vec3{0.05f, -0.03f, -0.10f}, hub, {0.075f, 0.055f}, sides, LEG_PAINT);
            addRod(side, hub - LEFT * 0.02f, hub + LEFT * 0.12f, {0.05f, 0.05f}, sides, LEG_PAINT);
            const Vec3 top{
                m_fuselage.at(m_fuselage.aroundAt(hub.z + 0.02f, 1.62f + m_plan.m_stations.m_lift), hub.z + 0.02f).x +
                    0.03f,
                1.62f + m_plan.m_stations.m_lift,
                hub.z + 0.02f};
            const Vec3 joint = top + (hub - top) * 0.46f;
            addRod(side, top, joint, {0.062f, 0.062f}, sides, LEG_PAINT);
            addRod(side, joint, hub, {0.042f, 0.042f}, sides, metal(Metal::ALUMINIUM));
            if (m_isNear) {
                side.addBox(top - LEFT * 0.03f, {0.07f, 0.11f, 0.10f}, 0.03f, 2, LEG_PAINT);
                side.addBox(hinge + Vec3{-0.02f, 0.135f, 0.02f}, {0.13f, 0.008f, 0.34f}, 0.004f, 1, own(0x232527));
            }
        });
        const Axle& rear = frame.m_axles[1];
        const Vec3 hub{0.0f, rear.m_wheelRadius, rear.m_along};
        const float forward = rear.m_along + 0.55f;
        const Vec3 root{0.0f, m_fuselage.at(-0.25f, forward).y + 0.03f, forward};
        const Vec3 fork = hub + Vec3{0.0f, rear.m_wheelRadius + 0.09f, 0.10f};
        addRod(m_body, root, fork, {0.055f, 0.045f}, sides, LEG_PAINT);
        const Vec3 above{0.0f, m_fuselage.at(-0.25f, rear.m_along - 0.10f).y + 0.03f, rear.m_along - 0.10f};
        addRod(m_body, above, fork, {0.040f, 0.032f}, sides, metal(Metal::ALUMINIUM));
        addBothSides(m_body, [&](MeshDraft& side) {
            const float out = 0.5f * rear.m_tyreWidth + 0.03f;
            addRod(side, fork, fork + LEFT * out, {0.030f, 0.030f}, sides, LEG_PAINT);
            addRod(side, fork + LEFT * out, hub + LEFT * out, {0.030f, 0.024f}, sides, LEG_PAINT);
        });
    }

    void addFittings() {
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(11.3f)), UP, 0.26f);
        addAerial(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(8.4f)), -UP, 0.24f);
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 foot = m_fuselage.at(0.235f, m_aircraft.along(1.06f));
            const Vec3 tip = m_fuselage.at(0.195f, m_aircraft.along(1.62f));
            addRod(side, foot + UP * 0.006f, tip + UP * 0.012f, {0.011f, 0.007f}, 5, {Finish::TRIM});
            const float along = m_aircraft.along(1.72f);
            const Vec3 probe = m_fuselage.at(m_fuselage.aroundAt(along, 2.02f + m_plan.m_stations.m_lift), along);
            addRod(side, probe, probe + Vec3{0.06f, 0.05f, 0.02f}, {0.014f, 0.012f}, 6, metal(Metal::STEEL));
            addRod(
                side,
                probe + Vec3{0.06f, 0.05f, 0.0f},
                probe + Vec3{0.06f, 0.05f, 0.20f},
                {0.012f, 0.007f},
                6,
                metal(Metal::STEEL));
            for (const float station : {8.9f, 9.35f}) {
                const float at = m_aircraft.along(station);
                const SheetPoint face = m_fuselage.faceAt(0.03f, at);
                side.addBox(face.m_position, {0.03f, 0.018f, 0.11f}, 0.008f, 1, metal(Metal::ALUMINIUM));
            }
        });
        const Outline locker = m_dress.door(7.6f, 0.42f, 1.10f, 1.80f, 0.06f);
        addJoint(m_aircraft, m_body, m_fuselage, locker, 0.016f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(locker), 0.016f);
        const float along = m_aircraft.along(0.95f);
        const Vec3 lamp = m_fuselage.at(-0.25f, along) - UP * 0.10f;
        const Vec3 way = normalize(Vec3{0.0f, -0.25f, 1.0f});
        const std::array ball{
            LathePoint{0.0f, -0.13f},
            LathePoint{0.095f, -0.09f},
            LathePoint{0.13f, 0.0f},
            LathePoint{0.112f, 0.068f},
            LathePoint{0.102f, 0.074f}};
        const std::array glass{LathePoint{0.102f, 0.074f}, LathePoint{0.0f, 0.088f}};
        m_body.addSmoothLathe(lamp, way, ball, 20, DARK_METAL);
        m_body.addSmoothLathe(lamp, way, glass, 20, signal(Signal::LANDING));
        addRod(m_body, lamp, lamp + UP * 0.14f, {0.036f, 0.045f}, 8, DARK_METAL);
    }

    void addLights() {
        MeshDraft& tail = m_aircraft[Part::TAIL];
        const Vec3 crown = m_plan.m_fin.middleAt(1.0f, 0.45f);
        addSignal(m_aircraft, tail, crown + UP * 0.008f, UP, 0.055f, Signal::RED_FLASH);
        addSignal(m_aircraft, tail, m_plan.m_fin.middleAt(0.97f, 1.0f) - AHEAD * 0.005f, -AHEAD, 0.026f, Signal::WHITE);
        const Vec3 tip = m_plan.m_tailplane.middleAt(1.0f, 0.4f) + LEFT * 0.004f;
        addSignal(m_aircraft, tail, tip, LEFT, 0.032f, Signal::RED);
        addSignal(m_aircraft, tail, tip * Vec3{-1.0f, 1.0f, 1.0f}, -LEFT, 0.032f, Signal::GREEN);
        addSignal(m_aircraft, m_body, m_fuselage.at(-0.25f, m_aircraft.along(6.8f)), -UP, 0.055f, Signal::RED_FLASH);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
    bool m_isShrouded = false;
};

}  // namespace

void addTransportHelicopter(AircraftDraft& aircraft) {
    TransportHelicopter(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
