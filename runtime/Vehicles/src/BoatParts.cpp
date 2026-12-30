#include "BoatParts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Moulding.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Dress COWL = own(0x17191C);
constexpr Dress LEG = own(0x24272B);

/// The way a line goes at one of its points.
Vec3 wayAt(std::span<const Vec3> line, std::size_t index) {
    const std::size_t before = index == 0 ? 0 : index - 1;
    const std::size_t after = std::min(index + 1, line.size() - 1);
    return normalize(line[after] - line[before]);
}

}  // namespace

Vec3 BoatDraft::sheer(float place, float inwards, float above) const {
    const Vec3 edge = m_plan.m_hull.sheer(m_plan.m_hull.shareAt(place));
    return {std::max(edge.x - inwards, 0.0f), edge.y + above, edge.z};
}

void addMoulding(
    MeshDraft& draft,
    std::span<const Vec3> line,
    std::span<const Vec2> profile,
    Dress dress,
    float shade) {
    std::vector<float> lengths{0.0f};
    for (std::size_t index = 1; index < line.size(); ++index) {
        lengths.push_back(lengths.back() + length(line[index] - line[index - 1]));
    }
    const auto axesAt = [&](std::size_t index) {
        const Vec3 way = wayAt(line, index);
        const Vec3 side = normalize(cross(UP, way));
        return std::pair(side, cross(way, side));
    };
    const std::vector<float> columns = evenly(0.0f, static_cast<float>(line.size() - 1), line.size() - 1);
    for (std::size_t corner = 0; corner < profile.size(); ++corner) {
        const Vec2 from = profile[corner];
        const Vec2 to = profile[(corner + 1) % profile.size()];
        const Vec2 facing = normalize(Vec2{to.y - from.y, from.x - to.x});
        draft.add(
            Sheet{
                columns,
                evenly(0.0f, 1.0f, 1),
                [&](float along, float across) {
                    const auto index = static_cast<std::size_t>(std::lround(along));
                    const auto [side, up] = axesAt(index);
                    const Vec2 place = from + (to - from) * across;
                    return SheetPoint{
                        .m_position = line[index] + side * place.x + up * place.y,
                        .m_normal = side * facing.x + up * facing.y,
                        .m_place = {lengths[index], place.x + place.y},
                        .m_shade = shade};
                }},
            dress);
    }
    for (const bool isFirst : {true, false}) {
        const std::size_t index = isFirst ? 0 : line.size() - 1;
        const auto [side, up] = axesAt(index);
        const Vec3 normal = wayAt(line, index) * (isFirst ? -1.0f : 1.0f);
        const auto vertexAt = [&](std::size_t corner) {
            return ShapeVertex{
                .m_position = line[index] + side * profile[corner].x + up * profile[corner].y,
                .m_normal = normal,
                .m_place = profile[corner],
                .m_finish = dress.m_finish,
                .m_pattern = dress.m_pattern,
                .m_shade = shade,
                .m_colour = dress.m_colour};
        };
        for (std::size_t corner = 1; corner + 1 < profile.size(); ++corner) {
            draft.addTriangle(vertexAt(0), vertexAt(corner), vertexAt(corner + 1));
        }
    }
}

std::vector<Vec3>
alongSheer(const BoatDraft& boat, float first, float last, std::size_t count, float inwards, float above) {
    std::vector<Vec3> line;
    for (const float along : evenly(first, last, count)) {
        const Vec3 edge = boat.m_plan.m_hull.sheer(along);
        line.push_back({std::max(edge.x - inwards, 0.0f), edge.y + above, edge.z});
    }
    return line;
}

std::vector<Vec3> aroundBow(std::vector<Vec3> line) {
    for (std::size_t index = line.size(); index-- > 0;) {
        line.push_back(mirrored(line[index]));
    }
    return line;
}

void addSkirt(MeshDraft& draft, const Outline& top, float high, const Outline& foot, float low, Dress dress) {
    float around = 0.0f;
    for (std::size_t corner = 0; corner < top.size(); ++corner) {
        const Corner& next = top[(corner + 1) % top.size()];
        around += top[corner].m_along * next.m_up - next.m_along * top[corner].m_up;
    }
    const float side = around > 0.0f ? 1.0f : -1.0f;
    const auto at = [](const Corner& corner, float height) { return Vec3{corner.m_along, height, corner.m_up}; };
    for (std::size_t corner = 0; corner < top.size(); ++corner) {
        const std::size_t next = (corner + 1) % top.size();
        const std::array upper{at(top[corner], high), at(top[next], high)};
        const std::array lower{at(foot[corner], low), at(foot[next], low)};
        const Vec3 along = upper[1] - upper[0];
        draft.addStrip(upper, lower, Vec3{along.z, 0.0f, -along.x} * side, dress, 0.8f);
    }
}

void addCushion(BoatDraft& boat, const Vec3& middle, const Vec3& half, const Quat& turn, Dress dress) {
    const float round = std::min({0.045f, 0.6f * half.x, 0.6f * half.y, 0.6f * half.z});
    boat[Part::BODY].addBox(middle, half, round, boat.m_detail.m_isFar ? 0 : boat.m_detail.m_edgeSteps, dress, turn);
}

void addRail(BoatDraft& boat, MeshDraft& draft, std::initializer_list<Vec3> points, float radius) {
    if (!boat.m_detail.m_hasRods) {
        return;
    }
    const std::vector<Vec3> line = smoothLine(points, boat.pieces(8, 2));
    draft.addTube(line, radius, boat.pieces(10), {Finish::BRIGHT});
    if (!boat.m_detail.m_hasMarks) {
        return;
    }
    for (const Vec3& foot : {line.front(), line.back()}) {
        addRod(
            draft,
            foot - UP * 0.012f,
            foot + UP * 0.008f,
            {2.0f * radius, 1.8f * radius},
            boat.pieces(12),
            {Finish::BRIGHT});
    }
}

void addCleat(BoatDraft& boat, MeshDraft& draft, const Vec3& at, float size) {
    if (!boat.m_detail.m_hasMarks) {
        return;
    }
    const std::size_t sides = boat.pieces(8);
    for (const float along : {-0.022f, 0.022f}) {
        const Vec3 foot = at + AHEAD * (along * size);
        addRod(
            draft,
            foot - UP * 0.01f,
            foot + UP * (0.030f * size),
            {0.011f * size, 0.009f * size},
            sides,
            {Finish::BRIGHT});
    }
    const std::array horns{
        at + Vec3{0.0f, 0.040f, -0.075f} * size,
        at + Vec3{0.0f, 0.032f, -0.030f} * size,
        at + Vec3{0.0f, 0.032f, 0.030f} * size,
        at + Vec3{0.0f, 0.040f, 0.075f} * size};
    draft.addTube(
        horns, std::array{0.006f * size, 0.011f * size, 0.011f * size, 0.006f * size}, sides, {Finish::BRIGHT});
}

void addCoil(BoatDraft& boat, MeshDraft& draft, const Vec3& at, float radius, Dress dress) {
    if (!boat.m_detail.m_hasMarks) {
        return;
    }
    const std::size_t around = boat.pieces(14, 6);
    const std::size_t turns = boat.m_detail.m_hasTrifles ? 3 : 1;
    std::vector<Vec3> line;
    for (std::size_t index = 0; index <= turns * around; ++index) {
        const float turned = static_cast<float>(index) / static_cast<float>(around);
        const float reach = radius * (1.0f - 0.22f * turned);
        line.push_back(at + Vec3{reach * std::cos(TURN * turned), 0.007f, reach * std::sin(TURN * turned)});
    }
    draft.addTube(line, 0.009f, boat.pieces(8), dress);
}

namespace {

CutoutMesh deckMesh(const BoatDraft& boat, Dress dress) {
    CutoutMesh mesh = cutoutMesh(boat.m_detail, dress, 0.0f, 0.0f);
    mesh.m_cell = boat.m_detail.m_cell * std::min(2.4f, 4.0f * boat.m_plan.m_frame.m_halfWidth);
    mesh.m_hasBack = false;
    return mesh;
}

}  // namespace

void addDeck(BoatDraft& boat, MeshDraft& draft, float first, float last, std::span<const Outline> holes, Dress dress) {
    const std::size_t steps = boat.pieces(22, 8);
    Outline outline;
    for (const float along : evenly(first, last, steps)) {
        const Vec3 edge = boat.m_plan.m_hull.sheer(along);
        outline.push_back({edge.x, edge.z, 0.0f});
    }
    for (std::size_t corner = outline.size(); corner-- > 0;) {
        outline.push_back({-outline[corner].m_along, outline[corner].m_up, 0.0f});
    }
    addCutout(draft, outline, holes, deckMesh(boat, dress), [&](const Vec2& at) {
        return Vec3{at.x, boat.m_plan.deckAt(at.x, at.y), at.y};
    });
}

std::vector<Vec3> rimOf(const BoatDraft& boat, const Outline& hole) {
    std::vector<Vec3> rim;
    for (const Vec2& at : edgeOf(hole, deckMesh(boat, {}))) {
        rim.push_back({at.x, boat.m_plan.deckAt(at.x, at.y), at.y});
    }
    rim.push_back(rim.front());
    return rim;
}

void addCockpit(BoatDraft& boat, MeshDraft& draft, const Outline& hole, float floor, Dress wall, Dress bottom) {
    const std::vector<Vec3> rim = rimOf(boat, hole);
    std::vector<Vec3> feet;
    float around = 0.0f;
    for (std::size_t index = 0; index < rim.size(); ++index) {
        const Vec2 at = boat.m_plan.m_hull.within({rim[index].x, rim[index].z}, floor, boat.m_plan.m_shell);
        feet.push_back({at.x, floor, at.y});
        const Vec3& next = rim[(index + 1) % rim.size()];
        around += rim[index].x * next.z - next.x * rim[index].z;
    }
    const float side = around > 0.0f ? 1.0f : -1.0f;
    /// How far a wall leans before it is made of several rows, as its pieces are twisted then.
    constexpr float LEAN = 0.02f;
    Outline outline;
    for (std::size_t index = 0; index + 1 < rim.size(); ++index) {
        const Vec3 along = rim[index + 1] - rim[index];
        const bool isLeaning = std::abs(feet[index].x - rim[index].x) > LEAN;
        const std::size_t rows = isLeaning ? boat.pieces(6, 1) : 1;
        const auto at = [&](std::size_t row) {
            const float down = static_cast<float>(row) / static_cast<float>(rows);
            return std::array{
                rim[index] + (feet[index] - rim[index]) * down,
                rim[index + 1] + (feet[index + 1] - rim[index + 1]) * down};
        };
        for (std::size_t row = 0; row < rows; ++row) {
            draft.addStrip(at(row), at(row + 1), Vec3{-along.z, 0.0f, along.x} * side, wall, 0.72f);
        }
        constexpr float SAME = 1.0e-3f;
        const Vec3& before = outline.empty() ? feet[rim.size() - 2] : feet[index - 1];
        if (length(feet[index] - before) > SAME) {
            outline.push_back({feet[index].x, feet[index].z, 0.0f});
        }
    }
    addFloor(boat, draft, outline, floor, bottom);
}

void addFloor(BoatDraft& boat, MeshDraft& draft, const Outline& outline, float height, Dress dress) {
    CutoutMesh mesh = cutoutMesh(boat.m_detail, dress, 0.0f, 0.0f);
    mesh.m_cell = 4.0f * boat.m_detail.m_cell;
    mesh.m_hasBack = false;
    mesh.m_shade = 0.70f;
    addCutout(draft, outline, {}, mesh, [&](const Vec2& at) { return Vec3{at.x, height, at.y}; });
}

void addOutboard(BoatDraft& boat) {
    const float size = boat.m_plan.m_motorSize;
    const Vec3& clamp = boat.m_plan.m_motor;
    const auto at = [&](float up, float along) { return clamp + Vec3{0.0f, up, along} * size; };
    MeshDraft& body = boat[Part::BODY];
    MeshDraft& motor = boat[Part::OUTBOARD];
    const bool isNear = boat.m_detail.m_hasMarks;

    if (boat.m_detail.m_isFar) {
        body.addBox(at(-0.10f, -0.06f), Vec3{0.10f, 0.15f, 0.07f} * size, 0.0f, 0, {Finish::TRIM});
    } else {
        for (const float side : {-1.0f, 1.0f}) {
            body.addBox(
                at(-0.10f, -0.035f) + LEFT * (0.105f * side * size),
                Vec3{0.014f, 0.15f, 0.055f} * size,
                0.008f,
                boat.m_detail.m_edgeSteps,
                {Finish::TRIM});
        }
        addRod(
            body,
            at(0.02f, -0.075f) - LEFT * (0.135f * size),
            at(0.02f, -0.075f) + LEFT * (0.135f * size),
            {0.022f * size, 0.022f * size},
            boat.pieces(12),
            {Finish::BRIGHT});
        if (isNear) {
            for (const float side : {-1.0f, 1.0f}) {
                addBolt(body, boat.m_detail, at(-0.06f, 0.024f) + LEFT * (0.105f * side * size), AHEAD, 0.016f * size);
            }
        }

        const std::array swivel{at(0.06f, -0.115f), at(-0.26f, -0.135f)};
        motor.addTube(swivel, 0.048f * size, boat.pieces(12), LEG);
    }

    const auto cut = [&](float up, float along, float wide, float behind, float ahead, float squareness) {
        return PodCut{at(up, along), wide * size, behind * size, ahead * size, squareness};
    };
    const std::array cowl{
        cut(0.115f, -0.225f, 0.135f, 0.215f, 0.175f, 3.2f),
        cut(0.180f, -0.230f, 0.168f, 0.270f, 0.215f, 3.2f),
        cut(0.330f, -0.235f, 0.182f, 0.300f, 0.225f, 3.2f),
        cut(0.500f, -0.245f, 0.176f, 0.300f, 0.205f, 3.0f),
        cut(0.600f, -0.260f, 0.150f, 0.270f, 0.165f, 2.8f),
        cut(0.650f, -0.275f, 0.105f, 0.205f, 0.105f, 2.6f)};
    const Pod hood(cowl, 0.012f * size);
    hood.addTo(motor, {.m_along = boat.pieces(18, 5), .m_around = boat.pieces(30, 8), .m_dress = COWL});
    if (isNear) {
        for (const float around : {0.0f, 0.5f}) {
            hood.addPatch(
                motor,
                {.m_around = around,
                 .m_along = 0.50f,
                 .m_halfAround = 0.085f,
                 .m_halfAlong = 0.085f,
                 .m_squareness = 4.0f},
                boat.pieces(16),
                0.003f,
                {Finish::CARGO});
        }
        std::vector<Vec3> joint;
        for (std::size_t index = 0; index <= boat.pieces(28, 10); ++index) {
            const float around = static_cast<float>(index) / static_cast<float>(boat.pieces(28, 10));
            joint.push_back(hood.at(around, 0.16f).m_position);
        }
        motor.addTube(joint, 0.005f * size, 5, {Finish::RUBBER});
    }

    const std::array leg{
        cut(0.120f, -0.215f, 0.100f, 0.145f, 0.120f, 2.6f),
        cut(0.020f, -0.215f, 0.080f, 0.110f, 0.095f, 2.4f),
        cut(-0.200f, -0.225f, 0.060f, 0.095f, 0.085f, 2.2f),
        cut(-0.420f, -0.240f, 0.046f, 0.105f, 0.085f, 2.0f),
        cut(-0.600f, -0.255f, 0.034f, 0.110f, 0.085f, 2.0f),
        cut(-0.725f, -0.262f, 0.030f, 0.095f, 0.095f, 2.0f)};
    Pod(leg).addTo(motor, {.m_along = boat.pieces(12, 4), .m_around = boat.pieces(18, 6), .m_dress = LEG});
    const auto plate = [&](float up, float wide, float ahead, float behind) {
        const Outline outline{
            {0.0f, clamp.z + ahead * size, 0.03f},
            {-wide * size, clamp.z + (ahead - 0.14f) * size, 0.05f},
            {-0.8f * wide * size, clamp.z + behind * size, 0.03f},
            {0.8f * wide * size, clamp.z + behind * size, 0.03f},
            {wide * size, clamp.z + (ahead - 0.14f) * size, 0.05f}};
        addSlab(motor, boat.m_detail, outline, clamp.y + up * size, 0.014f * size, LEG);
    };
    if (boat.m_detail.m_hasRods) {
        plate(-0.545f, 0.105f, -0.150f, -0.500f);
    }
    if (isNear) {
        plate(-0.440f, 0.060f, -0.140f, -0.370f);
    }
    const std::array gear{
        PodCut{at(-0.720f, -0.080f), 0.014f * size, 0.014f * size, 0.014f * size, 2.0f},
        PodCut{at(-0.720f, -0.120f), 0.040f * size, 0.040f * size, 0.040f * size, 2.0f},
        PodCut{at(-0.720f, -0.220f), 0.054f * size, 0.054f * size, 0.054f * size, 2.0f},
        PodCut{at(-0.720f, -0.350f), 0.048f * size, 0.048f * size, 0.048f * size, 2.0f}};
    Pod(gear).addTo(motor, {.m_along = boat.pieces(8), .m_around = boat.pieces(16, 6), .m_dress = LEG});
    const std::array skeg{
        cut(-0.750f, -0.240f, 0.012f, 0.090f, 0.095f, 2.0f), cut(-0.920f, -0.300f, 0.006f, 0.045f, 0.030f, 2.0f)};
    Pod(skeg).addTo(motor, {.m_along = 2, .m_around = boat.pieces(8), .m_dress = LEG});
    addPropeller(boat, at(-0.720f, -0.390f), 0.165f * size);
}

void addPropeller(BoatDraft& boat, const Vec3& middle, float radius) {
    MeshDraft& draft = boat[Part::PROPELLER];
    const Dress bronze = metal(Metal::ALUMINIUM);
    const std::array hub{
        LathePoint{0.0f, -0.42f * radius},
        LathePoint{0.24f * radius, -0.40f * radius},
        LathePoint{0.29f * radius, 0.34f * radius},
        LathePoint{0.24f * radius, 0.40f * radius},
        LathePoint{0.0f, 0.42f * radius}};
    draft.addLathe(middle, AHEAD, hub, boat.pieces(14, 6), bronze);
    constexpr std::size_t BLADES = 3;
    for (std::size_t blade = 0; blade < BLADES; ++blade) {
        const Quat turn = Quat::fromAxisAngle(AHEAD, TURN * static_cast<float>(blade) / BLADES);
        MeshDraft one;
        const std::size_t steps = boat.pieces(6, 2);
        addShell(
            one,
            {.m_columns = steps,
             .m_rows = steps,
             .m_thickness = 0.012f * radius,
             .m_outside = bronze,
             .m_inside = bronze},
            [&](float across, float out) {
                const float reach = radius * std::lerp(0.20f, 1.0f, out);
                const float chord = radius * (0.34f + 0.72f * std::sqrt(std::max(out * (1.0f - 0.82f * out), 0.0f)));
                const float pitch = std::lerp(1.05f, 0.42f, out);
                const float offset = (across - 0.5f) * chord;
                return Vec3{offset * std::cos(pitch), reach, offset * std::sin(pitch)};
            });
        one.place(turn, middle);
        draft.append(one);
    }
}

void addHelm(BoatDraft& boat, float radius, Dress dress) {
    MeshDraft& draft = boat[Part::STEERING_WHEEL];
    const Vec3& middle = boat.m_plan.m_helm;
    const Vec3& axis = boat.m_plan.m_helmAxis;
    const Vec3 up = normalize(cross(axis, LEFT));
    const auto onRim = [&](float angle, float reach, float lift) {
        return middle + (LEFT * std::cos(angle) + up * std::sin(angle)) * reach + axis * lift;
    };
    std::vector<Vec3> rim;
    const std::size_t steps = boat.pieces(28, 8);
    for (std::size_t index = 0; index < steps; ++index) {
        rim.push_back(onRim(TURN * static_cast<float>(index) / static_cast<float>(steps), radius, 0.0f));
    }
    rim.push_back(rim.front());
    draft.addTube(rim, 0.014f, boat.pieces(10), dress);
    for (const float angle : {0.10f * TURN, 0.40f * TURN, 0.75f * TURN}) {
        addRod(
            draft,
            onRim(angle, 0.02f, -0.03f),
            onRim(angle, radius, 0.0f),
            {0.011f, 0.008f},
            boat.pieces(8),
            {Finish::BRIGHT});
    }
    addRod(draft, middle - axis * 0.055f, middle - axis * 0.012f, {0.034f, 0.030f}, boat.pieces(14), {Finish::BRIGHT});
    addRod(
        boat[Part::BODY],
        middle - axis * 0.190f,
        middle - axis * 0.045f,
        {0.040f, 0.026f},
        boat.pieces(12),
        {Finish::TRIM});
}

void addSideLights(BoatDraft& boat, MeshDraft& draft, const Vec3& at) {
    if (!boat.m_detail.m_hasMarks) {
        return;
    }
    for (const bool isLeft : {true, false}) {
        const float side = isLeft ? 1.0f : -1.0f;
        draft.addBox(
            at + LEFT * (0.024f * side),
            {0.022f, 0.016f, 0.034f},
            0.010f,
            boat.m_detail.m_edgeSteps,
            Dress{Finish::BEACON, static_cast<std::uint32_t>(isLeft ? Signal::RED : Signal::GREEN)});
    }
    draft.addBox(at + UP * 0.020f, {0.050f, 0.006f, 0.038f}, 0.004f, 1, {Finish::BRIGHT});
}

}  // namespace MakersDozen::Vehicles
