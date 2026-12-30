#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "AircraftBodies.h"
#include "FuselageDress.h"
#include "Pod.h"
#include "PropellerNose.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr float NOSE_ENDS = 3.6f;
constexpr float NACELLE_RADIUS = 0.62f;
constexpr float NACELLE_BEGINS = 1.25f;
/// How high the top of the float below a wing's tip rises above its edges.
constexpr float FLOAT_RISE = 0.24f;

/// Builds an aircraft with a high wing whose fuselage is a boat.
class FlyingBoat final {
public:
    explicit FlyingBoat(AircraftDraft& aircraft) :
            m_aircraft(aircraft),
            m_plan(aircraft.m_plan),
            m_fuselage(aircraft.m_plan.m_fuselage),
            m_hull(*aircraft.m_plan.m_hull),
            m_body(aircraft[Part::BODY]),
            m_dress(aircraft, m_body, m_fuselage),
            m_isNear(aircraft.m_detail.m_hasMarks) {
    }

    void build() {
        addFuselage();
        addSaddle();
        addWings();
        addNacelles();
        addTail();
        addWindows();
        addBlisters();
        if (m_isNear) {
            addDoors();
            addFittings();
        }
        addLights();
    }

private:
    void addFuselage() {
        const FuselageLines& lines = m_fuselage.lines();
        const float joint = m_aircraft.along(NOSE_ENDS);
        FuselageMesh mesh{
            .m_first = lines.m_tail.m_along,
            .m_last = joint,
            .m_from = 0.0f,
            .m_to = 0.5f,
            .m_along = m_aircraft.pieces(26, 5),
            .m_around = m_aircraft.pieces(28, 6),
            .m_dress = LARGE_SHEETS};
        m_fuselage.addTo(m_body, mesh);
        mesh.m_first = joint;
        mesh.m_last = lines.m_nose.m_along;
        mesh.m_along = m_aircraft.pieces(20, 5);
        m_fuselage.addTo(m_body, mesh);
        const std::size_t around = m_aircraft.pieces(14, 4);
        m_hull.addSides(m_body, {.m_along = m_aircraft.pieces(52, 10), .m_around = around, .m_dress = LARGE_SHEETS});
        m_hull.addStern(m_body, around, LARGE_SHEETS);
        m_hull.addStem(m_body, around, LARGE_SHEETS);
    }

    /// What joins the wing to the top of the fuselage.
    void addSaddle() {
        const auto along = [&](float station) { return m_aircraft.along(station); };
        const float lift = m_plan.m_stations.m_lift;
        const float wide = m_plan.m_wide;
        const Fuselage saddle(
            {.m_halfWidth =
                 {{along(12.2f), 0.30f * wide},
                  {along(10.8f), 0.62f * wide},
                  {along(8.6f), 0.86f * wide},
                  {along(7.0f), 0.80f * wide},
                  {along(5.6f), 0.34f * wide}},
             .m_top =
                 {{along(12.2f), 3.50f + lift},
                  {along(10.8f), 3.86f + lift},
                  {along(8.6f), 4.27f + lift},
                  {along(7.2f), 4.22f + lift},
                  {along(6.3f), 3.92f + lift},
                  {along(5.6f), 3.54f + lift}},
             .m_waist = {{along(8.0f), 3.34f + lift}},
             .m_foot = {{along(8.0f), 3.0f + lift}},
             .m_upper = {{0.0f, 3.2f}},
             .m_tail = {along(12.2f), 3.40f + lift, 1.0f},
             .m_nose = {along(5.6f), 3.42f + lift, 0.8f}});
        const float middle = along(8.0f);
        FuselageMesh mesh{
            .m_first = along(12.2f),
            .m_last = middle,
            .m_from = -0.02f,
            .m_to = 0.52f,
            .m_along = m_aircraft.pieces(12, 3),
            .m_around = m_aircraft.pieces(20, 5),
            .m_dress = LARGE_SHEETS};
        saddle.addTo(m_body, mesh);
        mesh.m_first = middle;
        mesh.m_last = along(5.6f);
        saddle.addTo(m_body, mesh);
    }

    void addWings() {
        const Wing& wing = *m_plan.m_wing;
        addWing(
            m_aircraft,
            wing,
            {.m_part = Part::WING_LEFT,
             .m_flaps = m_plan.m_wingFlaps,
             .m_upper = LARGE_SHEETS,
             .m_lower = LARGE_SHEETS,
             .m_flapDress = LARGE_SHEETS,
             .m_along = 20,
             .m_around = 11},
            true);
        MeshDraft left;
        addTipFloat(left);
        for (const float aside : {2.2f, 6.2f, 8.2f, 9.4f, 12.4f}) {
            if (!m_isNear) {
                break;
            }
            const Vec3 bracket = wing.at(wing.shareAside(aside), 0.76f, false);
            left.addBox(bracket - UP * 0.06f, {0.025f, 0.10f, 0.24f}, 0.015f, 1, LARGE_SHEETS);
        }
        const Vec3 lamp = wing.at(wing.shareAside(7.2f), 0.0f, true);
        const std::array glass{LathePoint{0.15f, -0.03f}, LathePoint{0.13f, 0.018f}, LathePoint{0.0f, 0.036f}};
        left.addSmoothLathe(lamp - AHEAD * 0.01f, AHEAD, glass, m_aircraft.pieces(18, 5), signal(Signal::LANDING));
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
    }

    void addTipFloat(MeshDraft& left) {
        const Wing& wing = *m_plan.m_wing;
        const BoatHull& hull = *m_plan.m_tipFloat;
        const std::size_t along = m_aircraft.pieces(20, 6);
        const std::size_t around = m_aircraft.pieces(7, 3);
        hull.addSides(left, {.m_along = along, .m_around = around, .m_dress = SMALL_SHEETS});
        hull.addStern(left, around, SMALL_SHEETS);
        hull.addStem(left, around, SMALL_SHEETS);
        const float aside = hull.aside();
        const auto topAt = [&](float across, float share) {
            const Vec3 edge = hull.sheer(share);
            const float turn = 2.0f * across - 1.0f;
            const float half = edge.x - aside;
            const float round = std::sqrt(std::max(1.0f - turn * turn, 0.0f));
            return Vec3{aside - turn * half, edge.y + FLOAT_RISE * round * std::min(half / 0.4f, 1.0f), edge.z};
        };
        constexpr float STEP = 0.02f;
        left.add(
            Sheet{
                evenly(0.0f, 1.0f, m_aircraft.pieces(9, 3)),
                evenly(0.0f, 1.0f, along),
                [&](float column, float row) {
                    const Vec3 ahead =
                        topAt(column, std::min(row + STEP, 1.0f)) - topAt(column, std::max(row - STEP, 0.0f));
                    const Vec3 outwards =
                        topAt(std::max(column - STEP, 0.0f), row) - topAt(std::min(column + STEP, 1.0f), row);
                    const Vec3 at = topAt(column, row);
                    return SheetPoint{at, normalize(cross(ahead, outwards)), {at.z, at.x}};
                }},
            SMALL_SHEETS);
        const float share = wing.shareAside(aside);
        const float middle = hull.shareAt(wing.middleAt(share, 0.42f).z);
        const Vec3 foot = topAt(0.5f, std::clamp(middle, 0.35f, 0.75f)) - UP * 0.04f;
        const Vec3 head = wing.at(share, 0.42f, false) + UP * 0.05f;
        addStrut(m_aircraft, left, foot, head, 1.05f, 0.17f, SMALL_SHEETS);
        if (m_aircraft.m_detail.m_hasRods) {
            const Vec3 inner = wing.at(wing.shareAside(aside - 1.5f), 0.36f, false) + UP * 0.03f;
            const Vec3 low = foot + (head - foot) * 0.22f;
            addStrut(m_aircraft, left, low, inner, 0.10f, 0.045f, SMALL_SHEETS);
        }
    }

    void addNacelles() {
        const Vec3& hub = m_plan.m_engine;
        const float wing = m_plan.m_wing->middleAt(m_plan.m_wing->shareAside(hub.x), 0.5f).y;
        const auto cut = [&](float back, float wide, float up, float down, float drop = 0.0f) {
            return PodCut{{hub.x, std::lerp(hub.y, wing, drop), hub.z - back}, wide, up, down, 2.2f};
        };
        const float radius = NACELLE_RADIUS;
        const std::array cuts{
            cut(6.1f, 0.05f, 0.05f, 0.05f, 1.0f),
            cut(5.0f, 0.28f, 0.24f, 0.24f, 1.0f),
            cut(3.8f, 0.46f, 0.46f, 0.42f, 0.8f),
            cut(2.6f, 0.56f, 0.58f, 0.58f, 0.4f),
            cut(1.7f, 0.98f * radius, 0.98f * radius, 1.02f * radius, 0.05f),
            cut(NACELLE_BEGINS, 0.985f * radius, 0.985f * radius, 0.985f * radius)};
        MeshDraft left;
        Pod(cuts, 0.02f)
            .addTo(
                left,
                {.m_along = m_aircraft.pieces(28, 7), .m_around = m_aircraft.pieces(36, 8), .m_dress = LARGE_SHEETS});
        const NosePlan nose{.m_hub = hub, .m_radius = radius, .m_length = NACELLE_BEGINS};
        addPropellerNose(m_aircraft, left, nose);
        m_aircraft[Part::WING_LEFT].append(left);
        m_aircraft[Part::WING_RIGHT].appendMirrored(left);
        const float reach = m_plan.m_frame.m_aircraft.m_propellerRadius;
        addNosePropeller(m_aircraft, Part::PROPELLER, hub, reach);
        addNosePropeller(m_aircraft, Part::PROPELLER_RIGHT, mirrored(hub), reach);
    }

    void addTail() {
        const WingBuild build{
            .m_part = Part::TAIL, .m_upper = LARGE_SHEETS, .m_lower = LARGE_SHEETS, .m_flapDress = LARGE_SHEETS};
        WingBuild plane = build;
        plane.m_flaps = {m_plan.m_elevator};
        plane.m_along = 10;
        addWing(m_aircraft, m_plan.m_tailplane, plane, true);
        WingBuild fin = build;
        fin.m_flaps = {m_plan.m_rudder};
        fin.m_along = 16;
        addWing(m_aircraft, m_plan.m_fin, fin, false);
        const auto top = [&](float station) {
            const float along = m_aircraft.along(station);
            return Vec3{0.0f, m_fuselage.lines().m_top.at(along), along};
        };
        const Vec3 join = m_plan.m_fin.middleAt(m_plan.m_fin.shareOf(1), 0.0f);
        const Wing root(
            {{.m_front = top(11.6f) - UP * 0.10f, .m_chord = 5.0f, .m_thick = 0.03f},
             {.m_front = top(13.2f) + UP * 0.20f, .m_chord = 3.6f, .m_thick = 0.045f},
             {.m_front = join + Vec3{0.0f, 0.10f, 0.02f}, .m_chord = 1.6f, .m_thick = 0.10f}});
        root.addTo(
            m_aircraft[Part::TAIL],
            {.m_along = m_aircraft.pieces(6, 2),
             .m_around = m_aircraft.pieces(8, 2),
             .m_upper = LARGE_SHEETS,
             .m_lower = LARGE_SHEETS,
             .m_closesLast = false});
        if (m_aircraft.m_detail.m_hasRods) {
            addBothSides(m_aircraft[Part::TAIL], [&](MeshDraft& side) {
                const Wing& level = m_plan.m_tailplane;
                const Vec3 outer = level.at(level.shareAside(2.3f), 0.35f, false) + UP * 0.03f;
                const float along = outer.z;
                const Vec3 inner = m_fuselage.at(0.14f, along) - UP * 0.04f;
                addStrut(m_aircraft, side, inner, outer, 0.14f, 0.05f, SMALL_SHEETS);
            });
        }
    }

    void addWindows() {
        m_dress.addPanes(
            {m_dress.corner(3.00f, 2.84f, 0.05f),
             m_dress.cornerAside(2.62f, 0.05f, 0.05f),
             m_dress.cornerAside(3.26f, 0.05f, 0.05f),
             m_dress.corner(3.34f, 3.22f, 0.05f)});
        m_dress.addPanes(
            {m_dress.corner(3.62f, 2.74f, 0.05f),
             m_dress.corner(3.10f, 2.76f, 0.05f),
             m_dress.corner(3.42f, 3.20f, 0.05f),
             m_dress.corner(3.64f, 3.22f, 0.05f)});
        m_dress.addPanes(
            {m_dress.corner(4.24f, 2.72f, 0.10f),
             m_dress.corner(3.72f, 2.74f, 0.05f),
             m_dress.corner(3.74f, 3.22f, 0.05f),
             m_dress.corner(4.12f, 3.22f, 0.12f)});
        for (const float station : {7.4f, 8.6f, 9.8f}) {
            m_dress.addPanes(m_dress.door(station, 0.20f, 2.30f, 2.72f, 0.16f));
        }
    }

    /// The bulging windows behind the wing, from which one looks down.
    void addBlisters() {
        const float along = m_aircraft.along(12.3f);
        const float around = m_fuselage.aroundAt(along, 2.72f + m_plan.m_stations.m_lift);
        const SheetPoint face = m_fuselage.faceAt(around, along);
        const Vec3 up = normalize(cross(AHEAD, face.m_normal));
        const Vec3 ahead = normalize(cross(face.m_normal, up));
        constexpr float HALF_LONG = 0.62f;
        constexpr float HALF_HIGH = 0.40f;
        constexpr float DEEP = 0.30f;
        MeshDraft left;
        const auto place = [&](float turn, float rise) {
            const float out = std::cos(rise);
            return face.m_position + (ahead * (HALF_LONG * std::cos(turn)) + up * (HALF_HIGH * std::sin(turn))) * out +
                   face.m_normal * (DEEP * std::sin(rise) - 0.03f);
        };
        constexpr float TURN = 6.2831853f;
        left.add(
            Sheet{
                evenly(0.0f, TURN, m_aircraft.pieces(26, 8)),
                evenly(0.0f, 0.25f * TURN, m_aircraft.pieces(8, 2)),
                [&](float turn, float rise) {
                    const Vec3 at = place(turn, rise);
                    const Vec3 way = ahead * (std::cos(turn) * std::cos(rise) / HALF_LONG) +
                                     up * (std::sin(turn) * std::cos(rise) / HALF_HIGH) +
                                     face.m_normal * (std::sin(rise) / DEEP);
                    return SheetPoint{at, normalize(way), {at.z, at.y}};
                }},
            {Finish::DARK_GLASS});
        if (m_isNear) {
            const auto addRib = [&](float first, float last, float from, float to) {
                std::vector<Vec3> line;
                for (const float share : evenly(0.0f, 1.0f, m_aircraft.pieces(20, 6))) {
                    line.push_back(place(std::lerp(first, last, share), std::lerp(from, to, share)));
                }
                left.addTube(line, 0.016f, 5, {Finish::PAINT});
            };
            addRib(0.0f, TURN, 0.12f, 0.12f);
            for (const float turn : {0.25f * TURN, 0.75f * TURN}) {
                addRib(turn, turn, 0.0f, 0.25f * TURN);
            }
        }
        m_body.append(left);
        m_body.appendMirrored(left);
    }

    void addDoors() {
        m_dress.addShutDoor(m_dress.door(5.55f, 0.42f, 1.75f, 3.10f), 0.30f);
        m_dress.addShutDoor(m_dress.door(11.2f, 0.40f, 2.02f, 3.16f), 0.26f);
        const Outline hatch{
            m_dress.cornerAside(1.95f, 0.30f, 0.08f),
            m_dress.cornerAside(1.35f, 0.30f, 0.08f),
            m_dress.cornerAside(1.35f, 0.02f, 0.02f),
            m_dress.cornerAside(1.95f, 0.02f, 0.02f)};
        addJoint(m_aircraft, m_body, m_fuselage, hatch, 0.02f);
        addJoint(m_aircraft, m_body, m_fuselage, m_dress.other(hatch), 0.02f);
    }

    void addFittings() {
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(4.7f)), UP, 0.34f);
        addAerial(m_aircraft, m_body, m_fuselage.at(0.25f, m_aircraft.along(12.9f)), UP, 0.30f);
        addBothSides(m_body, [&](MeshDraft& side) {
            const float along = m_aircraft.along(2.05f);
            const Vec3 probe = m_fuselage.at(m_fuselage.aroundAt(along, 2.2f + m_plan.m_stations.m_lift), along);
            addRod(side, probe, probe + LEFT * 0.12f, {0.018f, 0.014f}, 6, metal(Metal::STEEL));
            addRod(
                side,
                probe + LEFT * 0.115f,
                probe + Vec3{0.115f, 0.0f, 0.26f},
                {0.013f, 0.008f},
                6,
                metal(Metal::STEEL));
            std::vector<Vec3> rail;
            for (const float share : evenly(0.60f, 0.965f, 24)) {
                const Vec3 at = m_hull.sheer(share);
                rail.push_back(at + LEFT * 0.005f);
            }
            side.addTube(rail, 0.022f, 6, {Finish::CARGO, 1});
            for (const float share : {0.93f, 0.55f}) {
                const SheetPoint face = m_hull.faceAt(share, 0.12f);
                side.addBox(
                    face.m_position + face.m_normal * 0.02f,
                    {0.035f, 0.02f, 0.10f},
                    0.012f,
                    1,
                    metal(Metal::ALUMINIUM));
            }
        });
    }

    void addLights() {
        const Wing& wing = *m_plan.m_wing;
        const Vec3 tip = wing.middleAt(1.0f, 0.35f);
        addSignal(m_aircraft, m_aircraft[Part::WING_LEFT], tip, LEFT, 0.055f, Signal::RED);
        addSignal(m_aircraft, m_aircraft[Part::WING_RIGHT], mirrored(tip), -LEFT, 0.055f, Signal::GREEN);
        const Vec3 crown = m_plan.m_fin.middleAt(1.0f, 0.4f);
        addSignal(m_aircraft, m_aircraft[Part::TAIL], crown + UP * 0.006f, UP, 0.085f, Signal::RED_FLASH);
        const Vec3 rear = m_plan.m_fin.middleAt(0.30f, 1.0f);
        addSignal(m_aircraft, m_aircraft[Part::RUDDER], rear, -AHEAD, 0.04f, Signal::WHITE);
    }

    AircraftDraft& m_aircraft;
    const AircraftPlan& m_plan;
    const Fuselage& m_fuselage;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    FuselageDress m_dress;
    bool m_isNear = true;
};

}  // namespace

void addFlyingBoat(AircraftDraft& aircraft) {
    FlyingBoat(aircraft).build();
}

}  // namespace MakersDozen::Vehicles
