#include "AircraftParts.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "CabinDress.h"
#include "Moulding.h"
#include "WheelBuilder.h"
#include "Wing.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// How long the edges of a sheet around a fuselage with a radius of a metre are, against those of one on a car.
constexpr float CELL_ON_ROUND = 2.4f;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
/// How far a flap is from what is beside it along the span, as a share of that.
constexpr float FLAP_GAP = 0.0016f;

/// The turn that takes the way ahead to `way`.
Quat towards(const Vec3& way) {
    const Vec3 axis = cross(AHEAD, way);
    const float sine = length(axis);
    if (sine < 1.0e-5f) {
        return way.z > 0.0f ? Quat{} : Quat::fromAxisAngle(UP, 0.5f * TURN);
    }
    return Quat::fromAxisAngle(axis / sine, std::atan2(sine, dot(AHEAD, way)));
}

}  // namespace

Part rightOf(Part part) noexcept {
    switch (part) {
        case Part::WING_LEFT:
            return Part::WING_RIGHT;
        case Part::AILERON_LEFT:
            return Part::AILERON_RIGHT;
        case Part::FLAP_LEFT:
            return Part::FLAP_RIGHT;
        case Part::ELEVATOR_LEFT:
            return Part::ELEVATOR_RIGHT;
        case Part::RUDDER:
            return Part::RUDDER_RIGHT;
        case Part::GEAR_LEFT:
            return Part::GEAR_RIGHT;
        case Part::GEAR_DOOR_LEFT:
            return Part::GEAR_DOOR_RIGHT;
        case Part::PROPELLER:
            return Part::PROPELLER_RIGHT;
        case Part::DOOR_FRONT_LEFT:
            return Part::DOOR_FRONT_RIGHT;
        case Part::DOOR_REAR_LEFT:
            return Part::DOOR_REAR_RIGHT;
        default:
            return part;
    }
}

void addWing(AircraftDraft& aircraft, const Wing& wing, const WingBuild& build, bool hasRight) {
    const std::size_t along = aircraft.pieces(build.m_along, 1);
    const std::size_t around = aircraft.pieces(build.m_around, 2);
    const auto spanOf = [&](float first, float last) {
        const float share = (last - first) / (build.m_last - build.m_first) * static_cast<float>(along);
        return std::max<std::size_t>(static_cast<std::size_t>(std::lround(share)), 1);
    };
    MeshDraft fixed;
    const auto addFixed = [&](float first, float last, float rear) {
        if (last - first < 1.0e-3f) {
            return;
        }
        WingPiece piece{
            .m_first = first,
            .m_last = last,
            .m_rear = rear,
            .m_along = spanOf(first, last),
            .m_around = around,
            .m_upper = build.m_upper,
            .m_lower = build.m_lower,
            .m_closesFirst = false,
            .m_closesLast = last >= 1.0f};
        wing.addTo(fixed, piece);
    };
    const bool hasGaps = aircraft.m_detail.m_hasGaps;
    float reached = build.m_first;
    std::vector<std::pair<Part, MeshDraft>> turning;
    for (const Flap& flap : build.m_flaps) {
        if (!hasGaps) {
            break;
        }
        addFixed(reached, flap.m_first, 1.0f);
        addFixed(flap.m_first, flap.m_last, flap.m_hinge);
        MeshDraft piece;
        const float middle = 0.5f * (flap.m_first + flap.m_last);
        const float thick = length(wing.at(middle, flap.m_hinge, true) - wing.at(middle, flap.m_hinge, false));
        const float front = flap.m_hinge + 0.22f * thick / wing.chordAt(middle);
        wing.addTo(
            piece,
            {.m_first = flap.m_first + FLAP_GAP,
             .m_last = flap.m_last - FLAP_GAP,
             .m_front = front,
             .m_along = spanOf(flap.m_first, flap.m_last),
             .m_around = std::max<std::size_t>(around / 3, 1),
             .m_upper = build.m_flapDress,
             .m_lower = build.m_flapDress,
             .m_closesFirst = true});
        turning.emplace_back(flap.m_part, std::move(piece));
        for (const float edge : {flap.m_first, flap.m_last}) {
            std::vector<Vec3> upper;
            std::vector<Vec3> lower;
            for (const float chord : evenly(flap.m_hinge, 1.0f, 3)) {
                upper.push_back(wing.at(edge, chord, true));
                lower.push_back(wing.at(edge, chord, false));
            }
            const Vec3 span = wing.middleAt(flap.m_last, 0.5f) - wing.middleAt(flap.m_first, 0.5f);
            fixed.addStrip(upper, lower, normalize(span) * (edge == flap.m_first ? 1.0f : -1.0f), build.m_upper, 0.6f);
        }
        reached = flap.m_last;
    }
    addFixed(reached, build.m_last, 1.0f);
    if (build.m_edgeWidth > 0.0f && aircraft.m_detail.m_hasMarks) {
        wing.addTo(
            fixed,
            {.m_first = build.m_first,
             .m_last = std::min(build.m_last, 0.985f),
             .m_rear = build.m_edgeWidth,
             .m_along = along,
             .m_around = std::max<std::size_t>(around / 2, 2),
             .m_upper = build.m_edge,
             .m_lower = build.m_edge,
             .m_proud = 0.004f});
    }
    aircraft[build.m_part].append(fixed);
    for (const auto& [part, piece] : turning) {
        aircraft[part].append(piece);
    }
    if (hasRight) {
        aircraft[rightOf(build.m_part)].appendMirrored(fixed);
        for (const auto& [part, piece] : turning) {
            aircraft[rightOf(part)].appendMirrored(piece);
        }
    }
}

Hinge hingeOf(const Wing& wing, const Flap& flap) {
    const Vec3 first = wing.middleAt(flap.m_first, flap.m_hinge + 0.02f);
    const Vec3 last = wing.middleAt(flap.m_last, flap.m_hinge + 0.02f);
    return {(first + last) * 0.5f, normalize(last - first)};
}

void addLowerPatch(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Wing& wing,
    std::array<float, 2> span,
    std::array<float, 2> chord,
    Dress dress,
    float proud) {
    const std::size_t pieces = aircraft.pieces(4, 1);
    const Vec3 down = -wing.upAt(0.5f * (span[0] + span[1]));
    draft.add(
        Sheet{
            evenly(span[0], span[1], pieces),
            evenly(chord[0], chord[1], pieces),
            [&](float along, float share) {
                const Vec3 at = wing.at(along, share, false) + down * proud;
                return SheetPoint{at, down, {at.z, at.x}};
            }},
        dress);
}

void addLeg(AircraftDraft& aircraft, MeshDraft& draft, const GearLeg& leg, const LegBuild& build) {
    const bool isNear = aircraft.m_detail.m_hasMarks;
    const std::size_t sides = aircraft.pieces(12, 4);
    const Vec3 way = leg.m_axle - leg.m_hinge;
    const float radius = leg.m_radius;
    const Vec3 sleeve = leg.m_hinge + way * 0.56f;
    addRod(draft, leg.m_hinge, sleeve, {1.1f * radius, 1.1f * radius}, sides, LEG_PAINT);
    if (isNear) {
        addRod(draft, sleeve - way * 0.03f, sleeve + way * 0.01f, {1.28f * radius, 1.28f * radius}, sides, LEG_PAINT);
    }
    addRod(draft, sleeve, leg.m_axle, {0.72f * radius, 0.72f * radius}, sides, metal(Metal::ALUMINIUM));
    const Vec3 left = leg.m_axle + LEFT * build.m_reach[0];
    const Vec3 right = leg.m_axle - LEFT * build.m_reach[1];
    addRod(draft, left, right, {0.62f * radius, 0.62f * radius}, sides, LEG_PAINT);
    addRod(
        draft,
        leg.m_brace,
        leg.m_hinge + way * build.m_braceAt,
        {0.55f * radius, 0.55f * radius},
        aircraft.pieces(8, 3),
        LEG_PAINT);
    if (!isNear) {
        return;
    }
    addRod(
        draft, leg.m_axle - way * 0.10f, leg.m_axle + way * 0.02f, {1.02f * radius, 1.02f * radius}, sides, LEG_PAINT);
    const Vec3 upper = leg.m_hinge + way * 0.54f - AHEAD * (1.1f * radius);
    const Vec3 lower = leg.m_axle - way * 0.06f - AHEAD * (0.9f * radius);
    const Vec3 elbow = (upper + lower) * 0.5f - AHEAD * (0.55f * length(lower - upper));
    const std::array widths{0.42f * radius, 0.26f * radius};
    for (const float side : {-0.5f, 0.5f}) {
        const Vec3 apart = LEFT * (side * radius);
        addRod(draft, upper + apart, elbow, widths, 6, LEG_PAINT);
        addRod(draft, lower + apart, elbow, widths, 6, LEG_PAINT);
    }
    if (aircraft.m_detail.m_hasTrifles) {
        std::vector<Vec3> hose;
        for (const float share : evenly(0.05f, 0.96f, 8)) {
            const float slack = 0.5f * std::sin(0.5f * TURN * share);
            hose.push_back(leg.m_hinge + way * share + (LEFT * 0.7f + AHEAD * (0.95f + slack)) * radius);
        }
        draft.addTube(hose, 0.14f * radius, 5, {Finish::TRIM});
    }
    if (build.m_hasLamp) {
        const Vec3 at = leg.m_hinge + way * 0.34f + AHEAD * (1.7f * radius);
        const std::array bowl{
            LathePoint{0.0f, -0.6f * radius},
            LathePoint{0.75f * radius, -0.5f * radius},
            LathePoint{1.05f * radius, 0.1f * radius}};
        draft.addSmoothLathe(at, AHEAD, bowl, sides, LEG_PAINT);
        const std::array glass{LathePoint{1.05f * radius, 0.1f * radius}, LathePoint{0.0f, 0.22f * radius}};
        draft.addSmoothLathe(at, AHEAD, glass, sides, signal(Signal::LANDING));
    }
}

void unfold(MeshDraft& draft, const GearLeg& leg) {
    const Quat back = Quat::fromAxisAngle(normalize(leg.m_axis), -leg.m_fold);
    draft.place(back, leg.m_hinge - rotate(back, leg.m_hinge));
}

MeshDraft aircraftWheelOf(const Axle& axle, const GearLeg& leg, const ShapeDetail& detail) {
    const std::size_t segments = detail.pieces(32, 8);
    const float radius = axle.m_wheelRadius;
    const float rim = axle.m_rimRadius;
    const float half = 0.5f * axle.m_tyreWidth;
    const float wall = radius - rim;
    MeshDraft tyre;
    if (detail.m_isFar) {
        const std::array block{
            LathePoint{0.0f, -0.8f * half},
            LathePoint{radius, -0.8f * half},
            LathePoint{radius, 0.8f * half},
            LathePoint{0.0f, 0.8f * half}};
        tyre.addLathe({}, LEFT, block, segments, {Finish::RUBBER});
    } else {
        const std::array outline{
            LathePoint{rim, -0.72f * half, 0.6f},
            LathePoint{rim + 0.25f * wall, -0.95f * half},
            LathePoint{rim + 0.60f * wall, -0.98f * half},
            LathePoint{radius - 0.10f * wall, -0.74f * half},
            LathePoint{radius, -0.40f * half},
            LathePoint{radius, 0.40f * half},
            LathePoint{radius - 0.10f * wall, 0.74f * half},
            LathePoint{rim + 0.60f * wall, 0.98f * half},
            LathePoint{rim + 0.25f * wall, 0.95f * half},
            LathePoint{rim, 0.72f * half, 0.6f}};
        tyre.addSmoothLathe({}, LEFT, outline, segments, own(0x232426));
        const std::array face{
            LathePoint{rim, 0.72f * half, 0.8f},
            LathePoint{0.93f * rim, 0.76f * half},
            LathePoint{0.86f * rim, 0.44f * half, 0.75f},
            LathePoint{0.42f * rim, 0.34f * half, 0.8f},
            LathePoint{0.36f * rim, 0.66f * half},
            LathePoint{0.0f, 0.72f * half}};
        for (const float side : {1.0f, -1.0f}) {
            tyre.addLathe({}, LEFT * side, face, segments, own(0xB9BDBF));
            if (!detail.m_hasMarks) {
                continue;
            }
            constexpr std::size_t HOLES = 9;
            for (std::size_t hole = 0; hole < HOLES; ++hole) {
                const float angle = TURN * static_cast<float>(hole) / HOLES;
                const Vec3 at{side * 0.400f * half, 0.63f * rim * std::cos(angle), 0.63f * rim * std::sin(angle)};
                const std::array disc{LathePoint{0.10f * rim, 0.0f, 0.3f}, LathePoint{0.0f, 0.001f, 0.3f}};
                tyre.addLathe(at, LEFT * side, disc, 8, DARK_ROOM);
            }
        }
        if (detail.m_hasMarks) {
            for (const float at : {-0.24f, 0.0f, 0.24f}) {
                const std::array groove{
                    LathePoint{radius + 0.0008f, (at - 0.025f) * axle.m_tyreWidth, 0.3f},
                    LathePoint{radius + 0.0008f, (at + 0.025f) * axle.m_tyreWidth, 0.3f}};
                tyre.addLathe({}, LEFT, groove, segments, DARK_ROOM);
            }
        }
    }
    if (leg.m_apart <= 0.0f) {
        return tyre;
    }
    MeshDraft pair;
    pair.appendPlaced(tyre, {}, LEFT * leg.m_apart);
    pair.appendPlaced(tyre, {}, LEFT * -leg.m_apart);
    return pair;
}

void addBlades(AircraftDraft& aircraft, const BladeSet& set) {
    const ShapeDetail& detail = aircraft.m_detail;
    std::vector<WingCut> cuts;
    for (const BladeCut& cut : set.m_cuts) {
        const float leading = 0.25f * TURN - cut.m_pitch;
        const Vec3 ahead = AHEAD * std::cos(leading) - LEFT * std::sin(leading);
        cuts.push_back(
            {.m_front = UP * (cut.m_out * set.m_radius) + ahead * (0.42f * cut.m_chord) + LEFT * cut.m_swept +
                        AHEAD * cut.m_raised,
             .m_chord = cut.m_chord,
             .m_thick = cut.m_thick,
             .m_twist = leading});
    }
    const Wing blade(cuts, 0.02f);
    MeshDraft one;
    const std::size_t around = aircraft.pieces(6, 2);
    const std::size_t along = aircraft.pieces(2 * set.m_cuts.size(), detail.m_isFar ? 2 : set.m_cuts.size() - 1);
    const auto shareAt = [&](float out) {
        float least = 0.0f;
        float most = 1.0f;
        for (int step = 0; step < 14; ++step) {
            const float middle = 0.5f * (least + most);
            (blade.middleAt(middle, 0.42f).y < out * set.m_radius ? least : most) = middle;
        }
        return 0.5f * (least + most);
    };
    const float tip = set.m_tip > 0.0f && detail.m_hasMarks ? shareAt(1.0f - set.m_tip) : 1.0f;
    blade.addTo(
        one,
        {.m_last = tip,
         .m_along = along,
         .m_around = around,
         .m_upper = set.m_dress,
         .m_lower = set.m_dress,
         .m_closesFirst = true,
         .m_closesLast = tip >= 1.0f});
    if (tip < 1.0f) {
        blade.addTo(
            one,
            {.m_first = tip, .m_along = 2, .m_around = around, .m_upper = set.m_tipDress, .m_lower = set.m_tipDress});
    }
    const Quat turn = towards(set.m_axis);
    MeshDraft& draft = aircraft[set.m_part];
    for (std::size_t index = 0; index < set.m_count; ++index) {
        const float angle = TURN * static_cast<float>(index) / static_cast<float>(set.m_count);
        draft.appendPlaced(one, turn * Quat::fromAxisAngle(AHEAD, angle), set.m_middle);
    }
    const auto count = static_cast<float>(set.m_count);
    const float root = set.m_cuts.front().m_out;
    const std::array<float, 5> rings{root, 0.35f, 0.7f, 1.0f - set.m_tip, 1.0f};
    const std::size_t columns = aircraft.pieces(8, set.m_count < 4 ? 4 : 3) * set.m_count;
    MeshDraft& panes = aircraft.glass(set.m_part);
    for (std::size_t ring = 0; ring + 1 < rings.size(); ++ring) {
        const bool isTip = ring + 2 == rings.size();
        const auto film = [&](float around_, float out) {
            const Vec3 at{-std::sin(TURN * around_), std::cos(TURN * around_), 0.0f};
            const float wave = 0.5f + 0.5f * std::cos(TURN * around_ * count);
            SheetPoint point{set.m_middle + rotate(turn, at * (out * set.m_radius)), set.m_axis};
            point.m_shade = set.m_blur * (0.55f + 1.1f * wave * wave) * (1.15f - 0.55f * out);
            return point;
        };
        panes.add(
            Sheet{evenly(0.0f, 1.0f, columns), std::array{rings[ring], rings[ring + 1]}, film},
            isTip && set.m_tip > 0.0f ? set.m_tipDress : set.m_dress);
    }
}

void addJoint(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Outline& outline,
    float wide,
    float proud) {
    if (!aircraft.m_detail.m_hasMarks) {
        return;
    }
    const CutoutMesh mesh = cutoutMesh(aircraft.m_detail, own(0x4A4E52));
    const std::vector<Vec2> outer = edgeOf(outline, mesh);
    const SheetPlace place = fuselage.laying(proud);
    std::vector<Vec3> first;
    std::vector<Vec3> second;
    const std::size_t count = outer.size();
    for (std::size_t index = 0; index <= count; ++index) {
        const Vec2& before = outer[(index + count - 1) % count];
        const Vec2& at = outer[index % count];
        const Vec2& after = outer[(index + 1) % count];
        const Vec2 way{after.x - before.x, after.y - before.y};
        const float size = std::max(std::hypot(way.x, way.y), 1.0e-6f);
        first.push_back(place(at));
        second.push_back(place({at.x - way.y / size * wide, at.y + way.x / size * wide}));
    }
    const Corner& corner = outline.front();
    draft.addStrip(
        first, second, fuselage.faceAt(corner.m_up / fuselage.girth(), corner.m_along).m_normal, own(0x4A4E52));
}

float cellOn(const Fuselage& fuselage, float cell) {
    return CELL_ON_ROUND * std::sqrt(fuselage.girth() / TURN) * cell;
}

void addPatch(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Outline& outline,
    Dress dress,
    float proud) {
    CutoutMesh mesh = cutoutMesh(aircraft.m_detail, dress, 0.0f, 0.0f);
    mesh.m_hasBack = false;
    mesh.m_cell = cellOn(fuselage, mesh.m_cell);
    addCutout(draft, outline, {}, mesh, fuselage.laying(proud));
}

void addWindow(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Fuselage& fuselage,
    const Corner& middle,
    float halfWide,
    float halfHigh,
    Dress dress,
    float proud) {
    const std::size_t corners = aircraft.m_detail.m_hasMarks ? 10 : 4;
    std::vector<ShapeVertex> ring;
    for (std::size_t index = 0; index < corners; ++index) {
        const float angle = TURN * (static_cast<float>(index) + 0.5f) / static_cast<float>(corners);
        const auto squared = [](float value) { return std::copysign(std::pow(std::abs(value), 0.55f), value); };
        const Vec2 at{
            middle.m_along + halfWide * squared(std::cos(angle)) * (corners == 4 ? 1.2f : 1.0f),
            middle.m_up + halfHigh * squared(std::sin(angle)) * (corners == 4 ? 1.2f : 1.0f)};
        const SheetPoint point = fuselage.faceAt(at.y / fuselage.girth(), at.x);
        ShapeVertex vertex;
        vertex.m_position = point.m_position + point.m_normal * proud;
        vertex.m_normal = point.m_normal;
        vertex.m_place = at;
        vertex.m_finish = dress.m_finish;
        vertex.m_pattern = dress.m_pattern;
        vertex.m_colour = dress.m_colour;
        ring.push_back(vertex);
    }
    for (std::size_t index = 1; index + 1 < corners; ++index) {
        draft.addTriangle(ring[0], ring[index], ring[index + 1]);
    }
}

void addSignal(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& at, const Vec3& way, float radius, Signal kind) {
    const std::array dome{
        LathePoint{radius, -0.4f * radius},
        LathePoint{0.92f * radius, 0.35f * radius},
        LathePoint{0.55f * radius, 0.85f * radius},
        LathePoint{0.0f, radius}};
    draft.addSmoothLathe(at, way, dome, aircraft.pieces(12, 4), signal(kind));
}

void addAerial(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& foot, const Vec3& way, float high, Dress dress) {
    if (!aircraft.m_detail.m_hasMarks) {
        return;
    }
    const Wing blade(
        {{.m_front = foot - way * 0.05f + AHEAD * (0.42f * high), .m_chord = 0.95f * high, .m_thick = 0.12f},
         {.m_front = foot + way * (0.92f * high) + AHEAD * (-0.05f * high), .m_chord = 0.42f * high, .m_thick = 0.14f},
         {.m_front = foot + way * high - AHEAD * (0.12f * high), .m_chord = 0.24f * high, .m_thick = 0.10f}});
    blade.addTo(draft, {.m_along = 2, .m_around = 4, .m_upper = dress, .m_lower = dress});
}

void addBoard(AircraftDraft& aircraft, MeshDraft& draft, const BoardPlan& plan) {
    const Seating seating{plan.m_middle, Quat::fromAxisAngle(LEFT, plan.m_lean)};
    const Dress black{Finish::CABIN};
    draft.addBox(
        seating.at({0.0f, 0.0f, 0.06f}),
        {plan.m_halfWide, plan.m_halfHigh, 0.06f},
        0.015f,
        aircraft.m_detail.m_edgeSteps,
        black,
        seating.m_turn);
    std::vector<Vec3> rim;
    std::vector<Vec3> edge;
    for (const float share : evenly(-1.0f, 1.0f, aircraft.pieces(10, 4))) {
        const float rise = 0.045f * (1.0f - share * share);
        rim.push_back(seating.at({share * plan.m_halfWide * 1.03f, plan.m_halfHigh - 0.004f + rise, 0.10f}));
        edge.push_back(seating.at({share * plan.m_halfWide * 1.03f, plan.m_halfHigh + 0.004f + rise, -plan.m_hood}));
    }
    draft.addStrip(rim, edge, UP, {Finish::TRIM});
    draft.addStrip(rim, edge, -UP, {Finish::TRIM}, 0.5f);
    const float pitch = 2.0f * plan.m_halfWide / static_cast<float>(plan.m_screens);
    constexpr std::array SCREENS{ScreenPattern::HORIZON, ScreenPattern::ENGINES, ScreenPattern::MAP};
    for (std::size_t screen = 0; screen < plan.m_screens; ++screen) {
        const float aside = plan.m_halfWide - (static_cast<float>(screen) + 0.5f) * pitch;
        const Seating pane{seating.at({aside, 0.10f * plan.m_halfHigh, -0.003f}), seating.m_turn};
        const float half = std::min(0.40f * pitch, 0.95f * plan.m_halfHigh);
        addPane(draft, pane, half, 0.72f * plan.m_halfHigh, dressOf(SCREENS[screen % SCREENS.size()]));
        if (aircraft.m_detail.m_hasTrifles) {
            for (const float side : {-1.0f, 1.0f}) {
                addKnob(
                    draft,
                    {seating.at({aside + side * 0.6f * half, -0.80f * plan.m_halfHigh, -0.004f}), seating.m_turn},
                    0.012f,
                    8);
            }
        }
    }
}

void addStick(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& foot, const Vec3& top) {
    const std::vector<Vec3> line = smoothLine({foot, foot + (top - foot) * 0.45f + AHEAD * 0.03f, top}, 4);
    draft.addTube(line, 0.012f, aircraft.pieces(8, 4), {Finish::TRIM});
    addRod(draft, top - UP * 0.045f, top + UP * 0.065f, {0.017f, 0.022f}, aircraft.pieces(10, 5), {Finish::TRIM});
    addRod(draft, foot - UP * 0.03f, foot + UP * 0.03f, {0.045f, 0.025f}, aircraft.pieces(10, 5), {Finish::RUBBER});
}

void addPedals(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& middle) {
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 at = middle + LEFT * (0.11f * side);
        draft.addBox(
            at,
            {0.05f, 0.07f, 0.012f},
            0.006f,
            aircraft.m_detail.m_edgeSteps,
            metal(Metal::ALUMINIUM),
            Quat::fromAxisAngle(LEFT, 0.5f));
        addRod(draft, at, at + Vec3{0.0f, -0.13f, 0.10f}, {0.010f, 0.010f}, 6, {Finish::TRIM});
    }
}

}  // namespace MakersDozen::Vehicles
