#include "CycleParts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "CycleFrame.h"
#include "Loft.h"
#include "Moulding.h"
#include "Spline.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float GRIP_LENGTH = 0.115f;
constexpr float GRIP_RADIUS = 0.0165f;
/// How much of a curve is left where the finest level has all of it, by how round its wheels are.
constexpr float FINEST_SEGMENTS = 40.0f;
constexpr float MOUTH_SHADE = 0.15f;

float bent(float share, float squareness) {
    return std::copysign(std::pow(std::abs(share), 2.0f / squareness), share);
}

/// The way from `from` to `to`, for a box whose length is along z.
Quat along(const Vec3& from, const Vec3& to) {
    const Vec3 way = normalize(to - from);
    return Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::atan2(way.x, way.z)) *
           Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -std::asin(std::clamp(way.y, -1.0f, 1.0f)));
}

void addGrip(MeshDraft& draft, const Vec3& middle, const Vec3& way, const CycleDraft& cycle) {
    const std::size_t sides = cycle.pieces(12, 3);
    const Vec3 half = way * (0.5f * GRIP_LENGTH);
    addRod(draft, middle - half, middle + half, {GRIP_RADIUS, GRIP_RADIUS}, sides, {Finish::RUBBER});
    if (cycle.m_detail.m_hasMarks) {
        const Vec3 collar = middle - half;
        addRod(draft, collar - way * 0.006f, collar + way * 0.004f, {0.021f, 0.021f}, sides, {Finish::RUBBER});
        const Vec3 end = middle + half;
        addRod(draft, end - way * 0.002f, end + way * 0.016f, {0.0150f, 0.0125f}, sides, {Finish::STEEL});
    }
}

/// The lever in front of a grip and the box with its switches beside it.
void addLever(MeshDraft& draft, const Vec3& grip, const Vec3& way, const CycleDraft& cycle) {
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const bool isBicycle = cycle.m_frame.m_style == BodyStyle::BICYCLE;
    const Vec3 inner = grip - way * (0.5f * GRIP_LENGTH + 0.028f);
    const Vec3 ahead{0.0f, isBicycle ? -0.022f : -0.008f, isBicycle ? 0.024f : 0.045f};
    const std::size_t sides = cycle.pieces(6, 3);
    if (!isBicycle) {
        draft.addBox(inner, {0.022f, 0.019f, 0.021f}, 0.008f, 1, {Finish::TRIM});
    }
    draft.addBox(inner - way * 0.03f + ahead * 0.4f, {0.012f, 0.013f, 0.020f}, 0.006f, 1, {Finish::TRIM});
    const std::array path{
        inner - way * 0.03f + ahead,
        inner + ahead * 1.05f,
        grip + ahead * 0.95f,
        grip + way * (0.5f * GRIP_LENGTH - 0.01f) + ahead * 1.12f};
    draft.addTube(path, isBicycle ? 0.0035f : 0.0050f, sides, {Finish::STEEL});
    if (cycle.m_detail.m_hasTrifles) {
        const auto cable = smoothLine(
            {inner - way * 0.035f + ahead,
             inner - way * 0.10f + ahead * 1.6f + Vec3{0.0f, 0.02f, 0.0f},
             cycle.onHead(0.03f, -0.02f, 0.06f),
             cycle.onHead(0.03f, -0.16f, 0.045f)},
            4);
        draft.addTube(cable, 0.0032f, 4, {Finish::TRIM});
    }
}

/// The half of a bar of racing bicycles left of `clamp`, bent forwards and down, with its hood.
void addDrop(MeshDraft& draft, const Vec3& clamp, const CycleDraft& cycle) {
    const Vec3& grip = cycle.m_frame.m_cycle.m_grip;
    const float wide = grip.x;
    const float high = clamp.y;
    const float back = clamp.z;
    const auto path = smoothLine(
        {{0.0f, high, back},
         {0.45f * wide, high, back},
         {0.85f * wide, high, back + 0.008f},
         {wide, high - 0.004f, back + 0.045f},
         {wide, high - 0.020f, back + 0.085f},
         {wide, high - 0.070f, back + 0.100f},
         {wide, high - 0.118f, back + 0.060f},
         {wide, high - 0.130f, back - 0.035f}},
        cycle.pieces(4, 1));
    draft.addTube(path, 0.0155f, cycle.pieces(10, 3), {Finish::RUBBER});
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const std::array hood{
        PodCut{{wide, high - 0.004f, back + 0.070f}, 0.015f, 0.018f, 0.016f},
        PodCut{{wide, high + 0.002f, back + 0.115f}, 0.016f, 0.020f, 0.020f},
        PodCut{{wide, high + 0.016f, back + 0.145f}, 0.013f, 0.026f, 0.018f}};
    Pod(hood, 0.012f).addTo(draft, cycle.pod(5, 8, {Finish::RUBBER}));
    const auto lever = smoothLine(
        {{wide, high - 0.002f, back + 0.145f},
         {wide - 0.004f, high - 0.050f, back + 0.150f},
         {wide - 0.010f, high - 0.115f, back + 0.115f}},
        cycle.pieces(3, 1));
    draft.addTube(lever, 0.005f, 5, {Finish::TRIM});
}

/// Where the lid of a box or a bag begins, against its height.
void addCase(MeshDraft& draft, const Vec3& middle, const Vec3& half, const CycleDraft& cycle, Dress lower, Dress lid) {
    const std::size_t steps = cycle.m_detail.m_isFar ? 0 : cycle.pieces(3, 1);
    const float rounding = steps == 0 ? 0.0f : 0.028f;
    const float seam = 0.62f;
    draft.addBox(
        middle - Vec3{0.0f, (1.0f - seam) * half.y, 0.0f}, {half.x, seam * half.y, half.z}, rounding, steps, lower);
    draft.addBox(
        middle + Vec3{0.0f, seam * half.y + 0.002f, 0.0f},
        {half.x + 0.004f, (1.0f - seam) * half.y, half.z + 0.004f},
        rounding,
        steps,
        lid);
    if (cycle.m_detail.m_hasMarks) {
        draft.addBox(
            middle + Vec3{0.0f, (2.0f * seam - 1.0f) * half.y, -half.z - 0.004f},
            {0.022f, 0.022f, 0.005f},
            0.004f,
            1,
            {Finish::STEEL});
    }
}

/// A basket of wires in front of the handlebars.
void addBasket(CycleDraft& cycle) {
    MeshDraft& draft = cycle[Part::STEERING_WHEEL];
    const CycleMeasures& measures = cycle.m_frame.m_cycle;
    const Vec3 middle{0.0f, measures.m_grip.y - 0.13f, measures.m_head.z + 0.21f};
    const auto corner = [&](float turn, float up) {
        const float flare = 1.0f + 0.14f * up;
        return middle + Vec3{
                            bent(std::cos(turn), 5.0f) * 0.165f * flare,
                            0.105f * up,
                            bent(std::sin(turn), 5.0f) * 0.115f * flare};
    };
    const std::size_t around = cycle.pieces(24, 8);
    const auto ring = [&](float up, float radius) {
        std::vector<Vec3> path;
        for (const float turn : evenly(0.0f, TURN, around)) {
            path.push_back(corner(turn, up));
        }
        path.back() = path.front();
        draft.addTube(path, radius, 4, {Finish::TRIM});
    };
    ring(1.0f, 0.0055f);
    ring(-1.0f, 0.004f);
    if (cycle.m_detail.m_hasMarks) {
        ring(0.35f, 0.0026f);
        ring(-0.35f, 0.0026f);
    }
    for (const float turn : evenly(0.0f, TURN, cycle.pieces(32, 8))) {
        addRod(draft, corner(turn, -1.0f), corner(turn, 1.0f), {0.0024f, 0.0024f}, 3, {Finish::TRIM});
    }
    draft.addBox(middle - Vec3{0.0f, 0.106f, 0.0f}, {0.135f, 0.002f, 0.092f}, 0.0f, 0, {Finish::TRIM});
    addBothSides(draft, [&](MeshDraft& side) {
        const Vec3 stem = measures.m_head + measures.m_headAxis * 0.03f;
        addRod(side, stem, middle + Vec3{0.05f, 0.03f, -0.115f}, {0.006f, 0.006f}, 5, {Finish::TRIM});
    });
}

/// `value` along the line through the points `from`[i], `to`[i], which goes on straight beyond its ends.
template <std::size_t COUNT>
float moved(float value, const std::array<float, COUNT>& from, const std::array<float, COUNT>& to) {
    std::size_t index = 0;
    if (value <= from.front()) {
        return value + to.front() - from.front();
    }
    if (value >= from.back()) {
        return value + to.back() - from.back();
    }
    while (value > from[index + 1]) {
        ++index;
    }
    return std::lerp(to[index], to[index + 1], (value - from[index]) / (from[index + 1] - from[index]));
}

std::array<float, 4> anchorsOf(const VehicleFrame& frame) {
    return {frame.lastAxle().m_along, frame.m_cycle.m_saddle.z, frame.m_cycle.m_head.z, frame.frontAxle().m_along};
}

float eased(float from, float to, float value) {
    const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

}  // namespace

CycleSpace::CycleSpace(const VehicleFrame& frame) : m_usual(cycleFrameOf({.m_body = frame.m_style})), m_frame(frame) {
}

Vec3 CycleSpace::onBody(const Vec3& place) const noexcept {
    const float lift = m_frame.m_engine.y - m_usual.m_engine.y;
    const float raised = m_frame.m_cycle.m_saddle.y - m_usual.m_cycle.m_saddle.y - lift;
    const float behind = 1.0f - eased(m_usual.m_cycle.m_saddle.z + 0.12f, m_usual.m_cycle.m_head.z, place.z);
    const float above = eased(m_usual.m_engine.y, m_usual.m_cycle.m_saddle.y - 0.05f, place.y);
    return {
        place.x * m_frame.m_cycle.m_halfBody / m_usual.m_cycle.m_halfBody,
        place.y + lift + raised * behind * above,
        moved(place.z, anchorsOf(m_usual), anchorsOf(m_frame))};
}

Vec3 CycleSpace::onHead(const Vec3& place) const noexcept {
    const Vec3 away = place - m_usual.m_cycle.m_head;
    const Vec3& usual = m_usual.m_cycle.m_headAxis;
    const Vec3& axis = m_frame.m_cycle.m_headAxis;
    const float up = dot(away, usual);
    const float ahead = away.z * usual.y - away.y * usual.z;
    return m_frame.m_cycle.m_head + Vec3{away.x, 0.0f, 0.0f} + axis * up + Vec3{0.0f, -axis.z, axis.y} * ahead;
}

std::size_t CycleDraft::pieces(std::size_t finest, std::size_t least) const noexcept {
    const float share = static_cast<float>(m_detail.m_wheelSegments) / FINEST_SEGMENTS;
    return std::max(static_cast<std::size_t>(std::lround(static_cast<float>(finest) * share)), least);
}

PodMesh CycleDraft::pod(std::size_t along, std::size_t around, Dress dress, float shade) const noexcept {
    return {.m_along = pieces(along, 2), .m_around = pieces(around, 6), .m_dress = dress, .m_shade = shade};
}

Vec3 CycleDraft::at(float x, float y, float z) const noexcept {
    return m_space.onBody({x, y, z});
}

Pod CycleDraft::body(std::span<const PodCut> cuts, float rounding) const {
    std::vector<PodCut> moved(cuts.begin(), cuts.end());
    for (PodCut& cut : moved) {
        cut.m_middle = m_space.onBody(cut.m_middle);
    }
    return Pod(moved, rounding);
}

Pod CycleDraft::head(std::span<const PodCut> cuts, float rounding) const {
    std::vector<PodCut> moved(cuts.begin(), cuts.end());
    for (PodCut& cut : moved) {
        cut.m_middle = m_space.onHead(cut.m_middle);
    }
    return Pod(moved, rounding);
}

Vec3 CycleDraft::onHead(float across, float up, float ahead) const noexcept {
    const Vec3& axis = m_frame.m_cycle.m_headAxis;
    return m_frame.m_cycle.m_head + axis * up + Vec3{across, 0.0f, 0.0f} + Vec3{0.0f, -axis.z, axis.y} * ahead;
}

Vec3 mirrored(const Vec3& point) noexcept {
    return {-point.x, point.y, point.z};
}

std::vector<Vec3> smoothLine(std::initializer_list<Vec3> points, std::size_t steps) {
    return smoothLine(std::span(points.begin(), points.size()), steps);
}

std::vector<Vec3> smoothLine(std::span<const Vec3> knots, std::size_t steps) {
    std::vector<Vec3> line;
    for (std::size_t index = 0; index + 1 < knots.size(); ++index) {
        const std::array near{
            knots[index == 0 ? 0 : index - 1],
            knots[index],
            knots[index + 1],
            knots[std::min(index + 2, knots.size() - 1)]};
        for (std::size_t step = 0; step < steps; ++step) {
            line.push_back(splineAt(near, static_cast<float>(step) / static_cast<float>(steps)));
        }
    }
    line.push_back(knots.back());
    return line;
}

void addRod(
    MeshDraft& draft,
    const Vec3& from,
    const Vec3& to,
    std::array<float, 2> radii,
    std::size_t sides,
    Dress dress,
    float shade) {
    const float size = length(to - from);
    if (size <= 0.0f) {
        return;
    }
    const std::array outline{
        LathePoint{0.0f, 0.0f, shade},
        LathePoint{radii[0], 0.0f, shade},
        LathePoint{radii[1], size, shade},
        LathePoint{0.0f, size, shade}};
    draft.addLathe(from, (to - from) / size, outline, sides, dress);
}

void addSpring(
    MeshDraft& draft,
    const Vec3& from,
    const Vec3& to,
    float radius,
    float turns,
    const CycleDraft& cycle,
    Dress dress) {
    if (!cycle.m_detail.m_hasMarks) {
        addRod(draft, from, to, {radius, radius}, cycle.pieces(8, 3), dress);
        return;
    }
    const Vec3 way = normalize(to - from);
    const Vec3 side = normalize(cross(way, Vec3{0.0f, 0.0f, 1.0f}));
    const Vec3 other = cross(way, side);
    const std::size_t steps = cycle.pieces(static_cast<std::size_t>(14.0f * turns));
    std::vector<Vec3> path;
    for (const float share : evenly(0.0f, 1.0f, steps)) {
        const float angle = TURN * turns * share;
        path.push_back(lerp(from, to, share) + side * (radius * std::cos(angle)) + other * (radius * std::sin(angle)));
    }
    draft.addTube(path, 0.16f * radius + 0.0015f, cycle.pieces(6, 4), dress);
}

void addDamper(MeshDraft& draft, const Vec3& from, const Vec3& to, const CycleDraft& cycle) {
    const std::size_t sides = cycle.pieces(10, 3);
    addRod(draft, from, lerp(from, to, 0.55f), {0.019f, 0.019f}, sides, {Finish::TRIM});
    addRod(draft, lerp(from, to, 0.5f), to, {0.009f, 0.009f}, sides, {Finish::STEEL});
    addSpring(draft, lerp(from, to, 0.12f), lerp(from, to, 0.90f), 0.030f, 6.5f, cycle, {Finish::CALIPER});
}

void addShell(MeshDraft& draft, const ShellMesh& mesh, const std::function<Vec3(float, float)>& place) {
    const auto at = [&](std::size_t column, std::size_t row) {
        const Vec3 point = place(
            static_cast<float>(column) / static_cast<float>(mesh.m_columns),
            static_cast<float>(row) / static_cast<float>(mesh.m_rows));
        return SheetPoint{.m_position = point};
    };
    const Sheet outside = Loft(mesh.m_columns + 1, mesh.m_rows + 1, at).whole();
    draft.add(outside, mesh.m_outside);
    Sheet inside = outside;
    inside.lift(-mesh.m_thickness);
    inside = inside.turned();
    inside.setShade(0.6f);
    draft.add(inside, mesh.m_inside);
    if (mesh.m_columns < 4) {
        return;
    }
    for (const SheetSide side :
         {SheetSide::FIRST_ROW, SheetSide::LAST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
        draft.addFlange(outside.border(side), mesh.m_thickness, mesh.m_outside);
    }
}

void addMudguard(MeshDraft& draft, const Mudguard& guard, const CycleDraft& cycle, Dress outside) {
    const ShellMesh mesh{
        .m_columns = cycle.pieces(10, 3), .m_rows = cycle.pieces(20, 5), .m_thickness = 0.004f, .m_outside = outside};
    addShell(draft, mesh, [&](float across, float down) {
        const float angle = std::lerp(guard.m_to, guard.m_from, down);
        const float side = 2.0f * across - 1.0f;
        const float end = std::min(down, 1.0f - down);
        const float narrow = 1.0f - 0.30f * std::pow(std::clamp(1.0f - end / 0.16f, 0.0f, 1.0f), 2.0f);
        const float radius = guard.m_radius - guard.m_drop * std::pow(std::abs(side), 2.6f);
        return guard.m_middle +
               Vec3{side * guard.m_halfWide * narrow, radius * std::cos(angle), radius * std::sin(angle)};
    });
}

Quat lookingAhead() noexcept {
    return Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * TURN);
}

void addLampPod(
    MeshDraft& draft,
    const Vec3& middle,
    const Quat& turn,
    const Vec3& half,
    const CycleDraft& cycle,
    Dress lamp,
    Dress housing) {
    const bool isRound = lamp.m_finish == Finish::INDICATOR || lamp.m_pattern <= 1;
    const float squareness = isRound ? 2.0f : 5.0f;
    const std::size_t around = cycle.pieces(24, 6);
    const auto at = [&](float angle, float size, float back) {
        return middle + rotate(
                            turn,
                            Vec3{
                                bent(std::cos(angle), squareness) * half.x * size,
                                bent(std::sin(angle), squareness) * half.y * size,
                                back});
    };
    const auto face = [&](float angle, float share) {
        const Vec3 out{std::cos(angle) * share * 0.35f, std::sin(angle) * share * 0.35f, -1.0f};
        SheetPoint point{at(angle, share, -0.12f * half.y * (1.0f - share * share)), normalize(rotate(turn, out))};
        point.m_place = {bent(std::cos(angle), squareness) * share, bent(std::sin(angle), squareness) * share};
        return point;
    };
    using Rings = std::vector<std::array<float, 2>>;
    const bool isFar = cycle.m_detail.m_isFar;
    draft.add(
        Sheet{evenly(0.0f, TURN, around), isFar ? std::vector{0.0f, 1.0f} : std::vector{0.0f, 0.6f, 1.0f}, face}, lamp);
    const Rings rings =
        isFar ? Rings{{1.0f, 0.0f}, {1.05f, 0.40f}, {0.0f, 1.0f}}
              : Rings{{1.0f, 0.0f}, {1.04f, -0.05f}, {1.10f, 0.02f}, {1.05f, 0.40f}, {0.70f, 0.85f}, {0.0f, 1.0f}};
    const auto shell = [&](std::size_t column, std::size_t row) {
        const float angle = TURN * static_cast<float>(column) / static_cast<float>(around);
        const auto [size, back] = rings[row];
        return SheetPoint{.m_position = at(angle, size, back * half.z)};
    };
    draft.add(Loft(around + 1, rings.size(), shell).whole(), housing);
}

void addCycleMirror(MeshDraft& draft, const Vec3& foot, const Vec3& middle, const CycleDraft& cycle, Dress housing) {
    constexpr float HALF_WIDE = 0.076f;
    constexpr float HALF_HIGH = 0.044f;
    const std::array stalk{
        foot, lerp(foot, middle, 0.5f) + Vec3{0.012f, 0.012f, 0.012f}, middle + Vec3{0.0f, -0.4f * HALF_HIGH, 0.014f}};
    draft.addTube(smoothLine(stalk, cycle.pieces(4, 1)), 0.0060f, cycle.pieces(8, 3), {Finish::TRIM});
    const auto cut = [&](float ahead, float size) {
        return PodCut{
            middle + Vec3{0.0f, 0.0f, ahead}, HALF_WIDE * size, HALF_HIGH * size, HALF_HIGH * size, 1.8f + size};
    };
    const std::array cuts{cut(0.0f, 0.97f), cut(0.012f, 1.0f), cut(0.022f, 0.86f), cut(0.031f, 0.52f)};
    PodMesh mesh = cycle.pod(8, 24, housing);
    mesh.m_firstEnd = Dress{Finish::TRIM};
    Pod(cuts, 0.003f).addTo(draft, mesh);
    if (!cycle.m_detail.m_isFar) {
        addPad(
            draft,
            {.m_middle = middle - Vec3{0.0f, 0.0f, 0.005f}},
            {.m_halfWide = 0.89f * HALF_WIDE, .m_halfHigh = 0.85f * HALF_HIGH, .m_bulge = 0.001f, .m_squareness = 2.7f},
            cycle.pieces(24, 8),
            {Finish::MIRROR});
    }
}

void addHandlebars(CycleDraft& cycle, const Vec3& clamp) {
    MeshDraft& bars = cycle[Part::STEERING_WHEEL];
    const CycleMeasures& measures = cycle.m_frame.m_cycle;
    const Handlebars kind = cycle.m_recipe.m_handlebars;
    const Vec3& grip = measures.m_grip;
    const std::size_t sides = cycle.pieces(10, 3);
    const bool isBicycle = cycle.m_frame.m_style == BodyStyle::BICYCLE;
    if (kind == Handlebars::DROPPED && isBicycle) {
        addBothSides(bars, [&](MeshDraft& side) { addDrop(side, clamp, cycle); });
        return;
    }
    addBothSides(bars, [&](MeshDraft& side) {
        const Vec3 way = normalize(
            Vec3{1.0f, kind == Handlebars::LOW ? -0.10f : -0.03f, kind == Handlebars::SWEPT ? -0.55f : -0.14f});
        const Vec3 inner = grip - way * (0.5f * GRIP_LENGTH + 0.07f);
        std::vector<Vec3> path;
        if (kind == Handlebars::LOW || (kind == Handlebars::DROPPED && !isBicycle)) {
            path = {Vec3{clamp.x, inner.y, clamp.z}, inner, grip};
            if (clamp.x <= 0.0f) {
                path = {clamp, inner, grip};
            } else {
                side.addBox(
                    {clamp.x, inner.y, clamp.z}, {0.034f, 0.016f, 0.034f}, 0.010f, cycle.pieces(2, 1), {Finish::TRIM});
            }
        } else if (kind == Handlebars::BRACED) {
            path = smoothLine(
                {Vec3{0.0f, clamp.y, clamp.z},
                 Vec3{0.055f, clamp.y, clamp.z},
                 lerp(Vec3{0.055f, clamp.y, clamp.z}, inner, 0.62f) + Vec3{0.0f, 0.018f, 0.0f},
                 inner,
                 grip},
                cycle.pieces(4, 1));
        } else if (kind == Handlebars::SWEPT) {
            path = smoothLine(
                {Vec3{0.0f, clamp.y, clamp.z},
                 Vec3{0.045f, clamp.y + 0.004f, clamp.z + 0.005f},
                 Vec3{0.45f * inner.x, std::lerp(clamp.y, inner.y, 0.8f), clamp.z + 0.02f},
                 inner,
                 grip},
                cycle.pieces(5, 2));
        } else {
            path = smoothLine(
                {Vec3{0.0f, clamp.y, clamp.z}, Vec3{0.05f, clamp.y, clamp.z}, inner, grip}, cycle.pieces(3, 1));
        }
        side.addTube(path, isBicycle ? 0.0125f : 0.0115f, sides, {isBicycle ? Finish::TRIM : Finish::STEEL});
        addGrip(side, grip, way, cycle);
        addLever(side, grip, way, cycle);
    });
    if (kind == Handlebars::BRACED) {
        const float across = 0.62f * grip.x;
        const Vec3 end = lerp(Vec3{0.0f, clamp.y, clamp.z}, grip, 0.60f) + Vec3{0.0f, 0.012f, 0.0f};
        const Vec3 brace{across * 0.62f, end.y, end.z};
        addRod(bars, mirrored(brace), brace, {0.008f, 0.008f}, sides, {Finish::STEEL});
        const std::array pad{
            PodCut{{0.0f, brace.y, brace.z - 0.024f}, 0.090f, 0.018f, 0.018f, 5.0f},
            PodCut{{0.0f, brace.y, brace.z + 0.024f}, 0.090f, 0.018f, 0.018f, 5.0f}};
        Pod(pad, 0.008f).addTo(bars, cycle.pod(3, 14, {Finish::SEAT}));
    }
    if (kind != Handlebars::LOW && cycle.m_detail.m_hasMarks) {
        bars.addBox({0.0f, clamp.y, clamp.z}, {0.034f, 0.020f, 0.022f}, 0.008f, cycle.pieces(2, 1), {Finish::TRIM});
    }
    if (cycle.m_recipe.m_luggage == Luggage::BASKET) {
        addBasket(cycle);
    }
}

void addPlateHolder(CycleDraft& cycle, const Vec3& foot, const Vec3& plate) {
    MeshDraft& holder = cycle[Part::BUMPER_REAR];
    const std::array arm{
        PodCut{plate + Vec3{0.0f, 0.02f, 0.012f}, 0.045f, 0.006f, 0.006f, 4.0f},
        PodCut{lerp(plate, foot, 0.5f) + Vec3{0.0f, 0.015f, -0.01f}, 0.032f, 0.010f, 0.010f, 3.0f},
        PodCut{foot, 0.040f, 0.014f, 0.014f, 3.0f}};
    Pod(arm, 0.002f).addTo(holder, cycle.pod(6, 10, {Finish::TRIM}));
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.22f);
    holder.addBox(plate, {0.102f, 0.066f, 0.004f}, 0.003f, 1, {Finish::TRIM}, lean);
    addPane(
        holder,
        {.m_middle = plate - rotate(lean, Vec3{0.0f, 0.0f, 0.006f}), .m_turn = lean},
        0.096f,
        0.060f,
        {Finish::PLATE});
    const Vec3 above = plate + Vec3{0.0f, 0.090f, 0.018f};
    addBothSides(holder, [&](MeshDraft& side) {
        const Vec3 lamp = above + Vec3{0.105f, 0.0f, -0.004f};
        addRod(side, above, lamp, {0.006f, 0.005f}, 6, {Finish::TRIM});
        addLampPod(
            side,
            lamp + Vec3{0.014f, 0.0f, -0.016f},
            {},
            {0.026f, 0.013f, 0.036f},
            cycle,
            {Finish::INDICATOR},
            {Finish::TRIM});
    });
    addLampPod(
        holder,
        plate + Vec3{0.0f, -0.084f, -0.002f},
        lean,
        {0.030f, 0.012f, 0.008f},
        cycle,
        {Finish::TAIL_LAMP, 2},
        {Finish::TRIM});
}

void addSilencer(
    MeshDraft& draft,
    const Vec3& from,
    const Vec3& to,
    float radius,
    float flatness,
    const CycleDraft& cycle,
    Dress dress) {
    const float wide = radius * flatness;
    const auto cut = [&](float share, float size) {
        return PodCut{lerp(from, to, share), wide * size, radius * size, radius * size, 2.6f};
    };
    const std::array cuts{cut(1.0f, 0.86f), cut(0.93f, 1.0f), cut(0.22f, 1.0f), cut(0.08f, 0.72f), cut(0.0f, 0.42f)};
    Pod(cuts, 0.004f).addTo(draft, cycle.pod(12, 18, dress));
    if (cycle.m_detail.m_isFar) {
        return;
    }
    const Vec3 way = normalize(to - from);
    const std::array mouth{
        LathePoint{0.62f * wide, 0.002f},
        LathePoint{0.62f * wide, 0.016f},
        LathePoint{0.52f * wide, 0.016f},
        LathePoint{0.50f * wide, 0.006f, MOUTH_SHADE},
        LathePoint{0.0f, 0.006f, MOUTH_SHADE}};
    draft.addLathe(to, way, mouth, cycle.pieces(18, 8), {Finish::STEEL});
}

void addChain(
    MeshDraft& draft,
    const Vec3& front,
    float frontRadius,
    const Vec3& rear,
    float rearRadius,
    const CycleDraft& cycle) {
    const bool isBicycle = cycle.m_frame.m_style == BodyStyle::BICYCLE;
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 from = front + Vec3{0.0f, side * frontRadius, 0.0f};
        const Vec3 to = rear + Vec3{0.0f, side * rearRadius, 0.0f};
        const Vec3 half{isBicycle ? 0.0030f : 0.0085f, isBicycle ? 0.0040f : 0.0080f, 0.5f * length(to - from)};
        draft.addBox(lerp(from, to, 0.5f), half, 0.0f, 0, {Finish::STEEL}, along(from, to), 0.45f);
    }
}

void addLuggage(CycleDraft& cycle, const Vec3& front, const Vec3& rear, float halfWide) {
    const Luggage kind = cycle.m_recipe.m_luggage;
    if (kind == Luggage::NONE || kind == Luggage::BASKET) {
        return;
    }
    MeshDraft& body = cycle[Part::BODY];
    const std::size_t sides = cycle.pieces(8, 3);
    const float top = std::max(front.y, rear.y) + 0.035f;
    addBothSides(body, [&](MeshDraft& side) {
        const auto rail = smoothLine(
            {{halfWide, front.y - 0.02f, front.z},
             {halfWide, top, front.z - 0.05f},
             {halfWide, top, rear.z + 0.04f},
             {0.8f * halfWide, top, rear.z},
             {0.0f, top, rear.z}},
            cycle.pieces(3, 1));
        side.addTube(rail, 0.0075f, sides, {Finish::TRIM});
        addRod(
            side,
            {halfWide, top, rear.z + 0.07f},
            {0.7f * halfWide, rear.y - 0.06f, rear.z + 0.13f},
            {0.006f, 0.006f},
            sides,
            {Finish::TRIM});
    });
    for (const float share : {0.25f, 0.5f, 0.75f}) {
        const Vec3 end{halfWide, top, std::lerp(front.z - 0.05f, rear.z, share)};
        addRod(body, mirrored(end), end, {0.0055f, 0.0055f}, sides, {Finish::TRIM});
    }
    const Vec3 middle{0.0f, top, 0.5f * (front.z + rear.z) - 0.02f};
    const bool isBicycle = cycle.m_frame.m_style == BodyStyle::BICYCLE;
    if (kind == Luggage::BOX) {
        const Vec3 half = isBicycle ? Vec3{0.15f, 0.10f, 0.17f} : Vec3{0.20f, 0.145f, 0.185f};
        addCase(body, middle + Vec3{0.0f, half.y + 0.012f, -0.03f}, half, cycle, {Finish::TRIM}, {Finish::PAINT});
        if (cycle.m_detail.m_hasMarks) {
            addLampPod(
                body,
                middle + Vec3{0.0f, 0.55f * half.y, -0.036f - half.z},
                {},
                {0.55f * half.x, 0.014f, 0.004f},
                cycle,
                {Finish::TAIL_LAMP, 3},
                {Finish::TRIM});
        }
    } else if (kind == Luggage::PANNIERS) {
        addBothSides(body, [&](MeshDraft& side) {
            const Vec3 half = isBicycle ? Vec3{0.055f, 0.155f, 0.14f} : Vec3{0.085f, 0.13f, 0.19f};
            addCase(
                side,
                {halfWide + half.x + 0.02f, top - half.y - 0.01f, middle.z - 0.04f},
                half,
                cycle,
                {Finish::TRIM},
                {isBicycle ? Finish::SEAT : Finish::PAINT});
        });
    }
}

}  // namespace MakersDozen::Vehicles
