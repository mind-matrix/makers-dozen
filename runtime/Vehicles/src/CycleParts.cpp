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
/// How far a bar is above the yoke that carries it, along the axis of the handlebars.
/// How far a clamp may slide up the leg of a fork from its usual place, in metres.
constexpr float CLAMP_RISE = 0.05f;
constexpr float RISER_LENGTH = 0.052f;
constexpr float GRIP_LENGTH = 0.115f;
constexpr float GRIP_RADIUS = 0.0165f;
/// How much of a curve is left where the finest level has all of it, by how round its wheels are.
constexpr float FINEST_SEGMENTS = 40.0f;
constexpr float MOUTH_SHADE = 0.15f;

float bent(float share, float squareness) {
    return std::copysign(std::pow(std::abs(share), 2.0f / squareness), share);
}

void addGrip(MeshDraft& draft, const Vec3& middle, const Vec3& way, const CycleDraft& cycle) {
    const std::size_t sides = cycle.pieces(12, 3);
    const Vec3 half = way * (0.5f * GRIP_LENGTH);
    const bool isLeather =
        cycle.m_frame.m_style == BodyStyle::BICYCLE && cycle.m_recipe.m_handlebars == Handlebars::SWEPT;
    const Dress dress{isLeather ? Finish::SEAT : Finish::RUBBER};
    addRod(draft, middle - half, middle + half, {GRIP_RADIUS, GRIP_RADIUS}, sides, dress);
    if (cycle.m_detail.m_hasMarks) {
        const Vec3 collar = middle - half;
        addRod(draft, collar - way * 0.006f, collar + way * 0.004f, {0.021f, 0.021f}, sides, {Finish::RUBBER});
        const Vec3 end = middle + half;
        addRod(draft, end - way * 0.002f, end + way * 0.016f, {0.0150f, 0.0125f}, sides, {Finish::STEEL});
    }
}

/// The lever in front of a grip, with the box of its switches and the reservoir of its brake.
void addLever(MeshDraft& draft, const Vec3& grip, const Vec3& way, const CycleDraft& cycle) {
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const BodyStyle style = cycle.m_frame.m_style;
    const bool isBicycle = style == BodyStyle::BICYCLE;
    const Vec3 inner = grip - way * (0.5f * GRIP_LENGTH + 0.028f);
    const Vec3 ahead{0.0f, isBicycle ? -0.022f : -0.008f, isBicycle ? 0.024f : 0.045f};
    const std::size_t sides = cycle.pieces(8, 3);
    const Vec3 mount = inner - way * 0.032f;
    if (!isBicycle) {
        draft.addBox(inner, {0.021f, 0.020f, 0.021f}, 0.008f, cycle.pieces(2, 1), {Finish::TRIM});
    }
    draft.addBox(
        mount + ahead * 0.42f,
        {0.013f, isBicycle ? 0.012f : 0.013f, 0.5f * std::abs(ahead.z) + 0.013f},
        0.006f,
        1,
        isBicycle ? Dress{Finish::TRIM} : metal(Metal::ALUMINIUM));
    const std::array path{
        mount + ahead * 0.92f,
        inner + ahead * 1.05f,
        grip + ahead * 0.92f,
        grip + way * (0.42f * GRIP_LENGTH) + ahead * 1.05f,
        grip + way * (0.5f * GRIP_LENGTH) + ahead * 1.22f};
    const auto line = smoothLine(path, cycle.pieces(3, 1));
    draft.addTube(line, isBicycle ? 0.0040f : 0.0052f, sides, metal(Metal::ALUMINIUM));
    if (cycle.m_detail.m_hasTrifles) {
        const Vec3& tip = path.back();
        draft.addBox(tip, Vec3{0.0070f, 0.0070f, 0.0070f}, 0.006f, 2, metal(Metal::ALUMINIUM));
    }
    if (style != BodyStyle::BICYCLE && style != BodyStyle::SCOOTER) {
        const Vec3 foot = mount + ahead * 0.55f + Vec3{0.0f, 0.006f, 0.0f};
        const std::array pot{
            LathePoint{0.0f, 0.0f},
            LathePoint{0.016f, 0.0f},
            LathePoint{0.017f, 0.030f},
            LathePoint{0.0195f, 0.031f},
            LathePoint{0.0195f, 0.040f},
            LathePoint{0.0f, 0.041f}};
        draft.addLathe(foot, normalize(Vec3{0.0f, 1.0f, -0.12f}), pot, cycle.pieces(16, 6), {Finish::TRIM});
    }
    if (style == BodyStyle::SCOOTER) {
        return;
    }
    addCable(
        draft,
        cycle,
        {mount + ahead * 0.8f,
         mount - way * 0.06f + ahead * 1.6f + Vec3{0.0f, 0.02f, 0.0f},
         cycle.onHead(0.03f, -0.02f, 0.06f),
         isBicycle ? cycle.onHead(0.012f, -0.115f, 0.016f) : cycle.onHead(0.03f, -0.14f, 0.020f)},
        isBicycle ? 0.0024f : 0.0032f);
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
        PodCut{{wide, high - 0.002f, back + 0.048f}, 0.0165f, 0.017f, 0.016f, 2.6f},
        PodCut{{wide, high + 0.003f, back + 0.085f}, 0.0165f, 0.017f, 0.020f, 2.8f},
        PodCut{{wide, high + 0.007f, back + 0.118f}, 0.0170f, 0.018f, 0.026f, 2.8f},
        PodCut{{wide, high + 0.020f, back + 0.142f}, 0.0150f, 0.024f, 0.032f, 2.6f},
        PodCut{{wide, high + 0.030f, back + 0.158f}, 0.0090f, 0.016f, 0.020f, 2.4f}};
    Pod(hood, 0.006f).addTo(draft, cycle.pod(12, 14, {Finish::RUBBER}));
    const std::array lever{
        PodCut{{wide, high - 0.006f, back + 0.138f}, 0.0100f, 0.0080f, 0.0080f, 2.6f},
        PodCut{{wide - 0.002f, high - 0.044f, back + 0.153f}, 0.0095f, 0.0050f, 0.0050f, 2.6f},
        PodCut{{wide - 0.006f, high - 0.082f, back + 0.146f}, 0.0085f, 0.0042f, 0.0042f, 2.6f},
        PodCut{{wide - 0.010f, high - 0.122f, back + 0.120f}, 0.0065f, 0.0036f, 0.0036f, 2.4f}};
    Pod(lever, 0.002f).addTo(draft, cycle.pod(10, 10, metal(Metal::ALUMINIUM)));
    addRod(
        draft,
        path.back(),
        path.back() - Vec3{0.0f, 0.0f, 0.006f},
        {0.0160f, 0.0130f},
        cycle.pieces(10, 4),
        metal(Metal::BLACK));
    addCable(
        draft,
        cycle,
        {{wide - 0.012f, high - 0.006f, back + 0.100f},
         {0.60f * wide, high - 0.030f, back + 0.075f},
         cycle.onHead(0.022f, -0.060f, 0.060f),
         cycle.onHead(0.012f, -0.115f, 0.016f)},
        0.0026f);
}

/// A basket of wires in front of the handlebars, which are held at `clamp`.
void addBasket(CycleDraft& cycle, const Vec3& clamp) {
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
        const Vec3 holder{0.030f, clamp.y, clamp.z};
        addRod(side, holder, middle + Vec3{0.05f, 0.105f, -0.131f}, {0.006f, 0.006f}, 5, {Finish::TRIM});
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

CutoutMesh CycleDraft::cutout(Dress dress, float thickness, float bevel) const noexcept {
    CutoutMesh mesh{.m_thickness = thickness, .m_bevel = bevel, .m_outside = dress};
    if (m_detail.m_isFar) {
        mesh.m_cell = 0.40f;
        mesh.m_turn = 0.0f;
        mesh.m_thickness = 0.0f;
        mesh.m_bevel = 0.0f;
        mesh.m_hasBack = false;
    } else if (!m_detail.m_hasMarks) {
        mesh.m_cell = 0.24f;
        mesh.m_turn = 1.6f;
        mesh.m_bevel = 0.0f;
    } else if (!m_detail.m_hasTrifles) {
        mesh.m_cell = 0.12f;
        mesh.m_turn = 0.75f;
    } else {
        mesh.m_cell = 0.055f;
        mesh.m_turn = 0.32f;
    }
    return mesh;
}

SkinMesh CycleDraft::skin(std::size_t along, std::size_t across, Dress dress, float thickness) const noexcept {
    return {
        .m_along = pieces(along, 3),
        .m_across = pieces(across, 1),
        .m_thickness = m_detail.m_isFar ? 0.0f : thickness,
        .m_dress = dress};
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

void addBolt(MeshDraft& draft, const CycleDraft& cycle, const Vec3& at, const Vec3& way, float radius, Dress dress) {
    if (!cycle.m_detail.m_hasTrifles) {
        return;
    }
    const std::array outline{
        LathePoint{radius, -0.4f * radius, 0.7f},
        LathePoint{0.88f * radius, 0.7f * radius},
        LathePoint{0.0f, 0.7f * radius}};
    draft.addLathe(at, way, outline, 6, dress);
}

void addPanel(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Outline& outline,
    std::span<const Outline> holes,
    const CutoutMesh& mesh,
    const SidePlace& out) {
    addCutout(draft, outline, holes, mesh, [&](const Junk::Core::Vec2& place) {
        return cycle.at(out(place.x, place.y), place.y, place.x);
    });
}

void addPlate(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Vec3& middle,
    const Outline& outline,
    std::span<const Outline> holes,
    float thick,
    Dress dress,
    float bevel) {
    CutoutMesh mesh = cycle.cutout(dress, thick, bevel);
    mesh.m_cell = 1.0f;
    mesh.m_inside = dress;
    addCutout(draft, outline, holes, mesh, [&](const Junk::Core::Vec2& place) {
        return middle + Vec3{0.0f, place.y, place.x};
    });
}

Outline ringOf(float along, float up, float radius, std::size_t count) {
    Outline ring;
    const float edge = radius * std::tan(0.5f * TURN / static_cast<float>(count));
    const float corner = radius / std::cos(0.5f * TURN / static_cast<float>(count));
    for (std::size_t index = 0; index < count; ++index) {
        const float angle = TURN * static_cast<float>(index) / static_cast<float>(count);
        ring.push_back({along + corner * std::sin(angle), up + corner * std::cos(angle), edge});
    }
    return ring;
}

void addCable(
    MeshDraft& draft,
    const CycleDraft& cycle,
    std::initializer_list<Vec3> points,
    float radius,
    Dress dress) {
    if (cycle.m_detail.m_hasTrifles) {
        draft.addTube(smoothLine(points, 5), radius, 5, dress);
    }
}

void addRadiator(MeshDraft& draft, const CycleDraft& cycle, const Vec3& middle, const Vec3& half, const Quat& turn) {
    draft.addBox(middle, half, 0.0f, 0, {Finish::GRILLE, RADIATOR_CORE}, turn, 0.75f);
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const std::size_t steps = cycle.pieces(2, 1);
    for (const float side : {-1.0f, 1.0f}) {
        draft.addBox(
            middle + rotate(turn, Vec3{side * (half.x + 0.010f), 0.0f, 0.0f}),
            {0.014f, half.y + 0.008f, half.z + 0.008f},
            0.008f,
            steps,
            metal(Metal::BLACK),
            turn);
        draft.addBox(
            middle + rotate(turn, Vec3{0.0f, side * half.y, 0.0f}),
            {half.x + 0.010f, 0.006f, half.z + 0.004f},
            0.003f,
            steps,
            metal(Metal::BLACK),
            turn);
    }
}

void addStand(MeshDraft& draft, const CycleDraft& cycle, const Vec3& from, const Vec3& to, Dress dress) {
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const std::size_t sides = cycle.pieces(10, 4);
    addRod(draft, from, to, {0.0095f, 0.0080f}, sides, dress);
    const Vec3 way = normalize(to - from);
    draft.addBox(from - Vec3{0.016f, 0.0f, 0.0f}, {0.032f, 0.020f, 0.022f}, 0.006f, 1, dress);
    draft.addBox(to + Vec3{0.012f, -0.002f, 0.0f}, {0.024f, 0.005f, 0.016f}, 0.004f, 1, dress);
    if (cycle.m_detail.m_hasTrifles) {
        addSpring(
            draft,
            from + Vec3{0.014f, 0.0f, 0.0f} + way * 0.02f,
            lerp(from, to, 0.62f) + Vec3{0.012f, 0.0f, 0.0f},
            0.0055f,
            12.0f,
            cycle,
            metal(Metal::STEEL));
    }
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
    const std::size_t sides = cycle.pieces(14, 3);
    addRod(draft, from, lerp(from, to, 0.55f), {0.020f, 0.020f}, sides, metal(Metal::ALUMINIUM));
    addRod(draft, lerp(from, to, 0.5f), to, {0.009f, 0.009f}, sides, metal(Metal::ALUMINIUM));
    addSpring(draft, lerp(from, to, 0.17f), lerp(from, to, 0.87f), 0.029f, 6.0f, cycle, {Finish::CALIPER});
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    for (const float share : {0.13f, 0.88f}) {
        addRod(
            draft,
            lerp(from, to, share - 0.018f),
            lerp(from, to, share + 0.018f),
            {0.037f, 0.037f},
            sides,
            metal(Metal::ALUMINIUM));
    }
    for (const Vec3& eye : {from, to}) {
        const Vec3 half{0.020f, 0.0f, 0.0f};
        addRod(draft, eye - half, eye + half, {0.016f, 0.016f}, sides, metal(Metal::BLACK));
        addRod(draft, eye - half * 1.35f, eye + half * 1.35f, {0.007f, 0.007f}, cycle.pieces(8, 4), {Finish::STEEL});
    }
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

void addCycleMirror(
    MeshDraft& draft,
    const Vec3& foot,
    const Vec3& middle,
    const CycleDraft& cycle,
    MirrorKind kind,
    Dress housing,
    Dress stalk) {
    const bool isRound = kind == MirrorKind::ROUND;
    const float wide = isRound ? 0.050f : kind == MirrorKind::WING ? 0.084f : 0.074f;
    const float high = isRound ? 0.050f : 0.043f;
    const float deep = isRound ? 0.024f : 0.040f;
    const auto pointAt = [&](float angle, float size, float back) {
        const float squareness = isRound ? 2.0f : 2.7f;
        const float x = bent(std::cos(angle), squareness);
        const float y = bent(std::sin(angle), squareness);
        const bool isWing = kind == MirrorKind::WING;
        const float narrow = isWing ? 1.0f - 0.34f * x : 1.0f;
        const float rise = isWing ? 0.20f * x : 0.0f;
        return middle + Vec3{x * wide * size, (y * narrow + rise) * high * size, back * deep};
    };
    const std::size_t around = cycle.pieces(32, 6);
    using Rings = std::vector<std::array<float, 2>>;
    const auto addRings = [&](const Rings& rings, Dress dress) {
        const auto shell = [&](std::size_t column, std::size_t row) {
            const float angle = TURN * static_cast<float>(column) / static_cast<float>(around);
            return SheetPoint{.m_position = pointAt(angle, rings[row][0], rings[row][1])};
        };
        draft.add(Loft(around + 1, rings.size(), shell).whole(), dress);
    };
    if (cycle.m_detail.m_isFar) {
        addRings({{0.0f, 0.0f}, {1.0f, 0.0f}, {0.8f, 0.7f}, {0.0f, 1.0f}}, housing);
    } else {
        addRings({{1.0f, 0.0f}, {1.03f, 0.12f}, {1.0f, 0.36f}, {0.84f, 0.70f}, {0.50f, 0.94f}, {0.0f, 1.0f}}, housing);
        addRings({{0.90f, 0.10f}, {0.93f, -0.02f}, {1.0f, 0.0f}}, {Finish::TRIM});
        const auto glass = [&](float angle, float size) {
            return SheetPoint{pointAt(angle, 0.92f * size, 0.06f), {0.0f, 0.0f, -1.0f}};
        };
        draft.add(Sheet{evenly(0.0f, TURN, around), std::array{0.0f, 1.0f}, glass}, {Finish::MIRROR});
    }
    const Vec3 end = middle + Vec3{0.0f, -0.35f * high, 0.45f * deep};
    const std::array knots{foot, lerp(foot, end, 0.55f) + Vec3{-0.012f, 0.022f, 0.006f}, end};
    draft.addTube(smoothLine(knots, cycle.pieces(5, 1)), isRound ? 0.0050f : 0.0070f, cycle.pieces(10, 3), stalk);
    if (cycle.m_detail.m_hasMarks) {
        const Vec3 way = normalize(knots[1] - foot);
        addRod(draft, foot - way * 0.006f, foot + way * 0.026f, {0.016f, 0.010f}, cycle.pieces(12, 5), {Finish::TRIM});
    }
}

Vec3 gripDirection(Handlebars kind) {
    return normalize(
        Vec3{1.0f, kind == Handlebars::LOW ? -0.10f : -0.03f, kind == Handlebars::SWEPT ? -0.55f : -0.14f});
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
    const Vec3 way = gripDirection(kind);
    const Vec3 inner = grip - way * (0.5f * GRIP_LENGTH + 0.07f);
    const Vec3 knee = lerp(Vec3{0.055f, clamp.y, clamp.z}, inner, 0.36f) + Vec3{0.0f, 0.012f, 0.0f};
    addBothSides(bars, [&](MeshDraft& side) {
        std::vector<Vec3> path;
        if (kind == Handlebars::LOW || (kind == Handlebars::DROPPED && !isBicycle)) {
            const float up = std::min((inner.y - clamp.y) / measures.m_headAxis.y, CLAMP_RISE);
            const Vec3 onLeg = clamp + measures.m_headAxis * up;
            path = {onLeg, inner, grip};
            if (clamp.x <= 0.0f) {
                path = {clamp, inner, grip};
            } else {
                const std::array ring{
                    LathePoint{0.0f, -0.016f},
                    LathePoint{0.037f, -0.016f},
                    LathePoint{0.037f, 0.016f},
                    LathePoint{0.0f, 0.016f}};
                side.addLathe(onLeg, measures.m_headAxis, ring, cycle.pieces(20, 6), metal(Metal::ALUMINIUM));
            }
        } else if (kind == Handlebars::BRACED) {
            path = smoothLine(
                {Vec3{0.0f, clamp.y, clamp.z},
                 Vec3{0.055f, clamp.y, clamp.z},
                 knee,
                 lerp(Vec3{0.055f, clamp.y, clamp.z}, inner, 0.66f) + Vec3{0.0f, 0.018f, 0.0f},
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
        const Dress bright = kind == Handlebars::SWEPT ? metal(Metal::ALUMINIUM) : Dress{Finish::TRIM};
        side.addTube(path, isBicycle ? 0.0125f : 0.0115f, sides, isBicycle ? bright : Dress{Finish::STEEL});
        addGrip(side, grip, way, cycle);
        addLever(side, grip, way, cycle);
    });
    if (kind == Handlebars::BRACED) {
        addRod(bars, mirrored(knee), knee, {0.008f, 0.008f}, sides, {Finish::STEEL});
        const std::array pad{
            PodCut{{0.0f, knee.y, knee.z - 0.024f}, 0.090f, 0.018f, 0.018f, 5.0f},
            PodCut{{0.0f, knee.y, knee.z + 0.024f}, 0.090f, 0.018f, 0.018f, 5.0f}};
        Pod(pad, 0.008f).addTo(bars, cycle.pod(3, 14, {Finish::SEAT}));
    }
    if (clamp.x <= 0.0f && !isBicycle && !cycle.m_detail.m_hasRods) {
        const Quat lean =
            Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, std::atan2(measures.m_headAxis.z, measures.m_headAxis.y));
        const Vec3 middle = clamp - measures.m_headAxis * (0.5f * RISER_LENGTH);
        bars.addBox(middle, {0.045f, 0.6f * RISER_LENGTH, 0.012f}, 0.0f, 0, metal(Metal::ALUMINIUM), lean);
    }
    if (clamp.x <= 0.0f && !isBicycle && cycle.m_detail.m_hasRods) {
        addBothSides(bars, [&](MeshDraft& side) {
            const Vec3 riser = clamp + Vec3{0.034f, 0.0f, 0.0f};
            const Vec3 foot = riser - measures.m_headAxis * RISER_LENGTH;
            addRod(side, foot, riser, {0.0145f, 0.0145f}, cycle.pieces(14, 4), metal(Metal::ALUMINIUM));
            const Quat lean =
                Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, std::atan2(measures.m_headAxis.z, measures.m_headAxis.y));
            side.addBox(riser, {0.0165f, 0.021f, 0.021f}, 0.007f, cycle.pieces(2, 1), metal(Metal::ALUMINIUM), lean);
            for (const float ahead : {-0.013f, 0.013f}) {
                const Vec3 bolt = riser + rotate(lean, Vec3{0.0f, 0.021f, ahead});
                addBolt(side, cycle, bolt, measures.m_headAxis, 0.0045f);
            }
        });
    }
    if (cycle.m_recipe.m_luggage == Luggage::BASKET) {
        addBasket(cycle, clamp);
    }
}

void addPlateHolder(CycleDraft& cycle, const Vec3& foot, const Vec3& plate) {
    MeshDraft& holder = cycle[Part::BUMPER_REAR];
    const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.24f);
    const auto onPlate = [&](float across, float up, float behind) {
        return plate + rotate(lean, Vec3{across, up, -behind});
    };
    const Vec3 low = onPlate(0.0f, 0.040f, 0.002f);
    const float size = length(foot - low);
    const Vec3 sag{0.0f, 0.16f * size, 0.0f};
    const auto onArm = [&](float share) {
        const float rest = 1.0f - share;
        return low * (rest * rest) + (lerp(low, foot, 0.5f) + sag) * (2.0f * share * rest) + foot * (share * share);
    };
    const Outline arm{
        {-0.050f, 0.0f, 0.010f},
        {-0.044f, 0.24f * size, 0.06f},
        {-0.026f, 0.55f * size, 0.06f},
        {-0.040f, size, 0.0f},
        {0.040f, size, 0.0f},
        {0.026f, 0.55f * size, 0.06f},
        {0.044f, 0.24f * size, 0.06f},
        {0.050f, 0.0f, 0.010f}};
    std::vector<Outline> windows;
    if (cycle.m_detail.m_hasMarks && size > 0.12f) {
        windows.push_back(
            {{-0.026f, 0.30f * size, 0.008f},
             {-0.014f, 0.54f * size, 0.008f},
             {0.014f, 0.54f * size, 0.008f},
             {0.026f, 0.30f * size, 0.008f}});
        windows.push_back(
            {{-0.013f, 0.62f * size, 0.008f},
             {-0.022f, 0.84f * size, 0.008f},
             {0.022f, 0.84f * size, 0.008f},
             {0.013f, 0.62f * size, 0.008f}});
    }
    addCutout(holder, arm, windows, cycle.cutout({Finish::TRIM}, 0.012f, 0.003f), [&](const Junk::Core::Vec2& place) {
        return onArm(place.y / size) + Vec3{place.x, 0.0f, 0.0f};
    });
    holder.addBox(foot, {0.042f, 0.016f, 0.030f}, 0.006f, cycle.pieces(2, 0), {Finish::TRIM});
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const Outline carrier{
        {-0.104f, 0.066f, 0.010f},
        {-0.104f, -0.066f, 0.010f},
        {-0.040f, -0.068f, 0.012f},
        {-0.034f, -0.100f, 0.008f},
        {0.034f, -0.100f, 0.008f},
        {0.040f, -0.068f, 0.012f},
        {0.104f, -0.066f, 0.010f},
        {0.104f, 0.066f, 0.010f}};
    addCutout(holder, carrier, {}, cycle.cutout({Finish::TRIM}, 0.006f, 0.002f), [&](const Junk::Core::Vec2& place) {
        return onPlate(place.x, place.y, 0.004f);
    });
    addPane(holder, {.m_middle = onPlate(0.0f, 0.0f, 0.0055f), .m_turn = lean}, 0.096f, 0.060f, {Finish::PLATE});
    holder.addBox(onPlate(0.0f, 0.070f, 0.010f), {0.046f, 0.010f, 0.016f}, 0.005f, 2, {Finish::TRIM}, lean);
    addLampPod(
        holder,
        onPlate(0.0f, -0.084f, 0.010f),
        lean,
        {0.030f, 0.011f, 0.010f},
        cycle,
        {Finish::TAIL_LAMP, 2},
        {Finish::TRIM});
    const Vec3 root = onArm(0.26f);
    addBothSides(holder, [&](MeshDraft& side) {
        const Vec3 lamp = root + Vec3{0.118f, 0.0f, -0.004f};
        addRod(side, root + Vec3{0.02f, 0.0f, 0.0f}, lamp, {0.0085f, 0.0060f}, cycle.pieces(10, 4), {Finish::RUBBER});
        addLampPod(
            side,
            lamp + Vec3{0.016f, 0.0f, -0.018f},
            {},
            {0.030f, 0.016f, 0.044f},
            cycle,
            {Finish::INDICATOR},
            {Finish::TRIM});
    });
    for (const float side : {-0.072f, 0.072f}) {
        addBolt(holder, cycle, onPlate(side, 0.050f, 0.007f), rotate(lean, Vec3{0.0f, 0.0f, -1.0f}), 0.0055f);
    }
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
        return PodCut{lerp(from, to, share), wide * size, radius * size, radius * size, 2.7f};
    };
    if (cycle.m_detail.m_isFar) {
        Pod(std::array{cut(1.0f, 0.95f), cut(0.2f, 1.0f), cut(0.0f, 0.5f)}).addTo(draft, cycle.pod(2, 6, dress));
        return;
    }
    const std::array body{cut(0.90f, 1.0f), cut(0.55f, 1.0f), cut(0.17f, 1.0f), cut(0.07f, 0.74f), cut(0.0f, 0.44f)};
    Pod(body).addTo(draft, cycle.pod(11, 24, dress));
    const std::array cap{cut(1.0f, 0.74f), cut(0.965f, 0.94f), cut(0.93f, 1.025f), cut(0.88f, 1.025f)};
    Pod(cap, 0.003f).addTo(draft, cycle.pod(6, 24, metal(Metal::BLACK)));
    const Vec3 way = normalize(to - from);
    const std::array mouth{
        LathePoint{0.60f * wide, -0.012f},
        LathePoint{0.60f * wide, 0.014f},
        LathePoint{0.51f * wide, 0.014f},
        LathePoint{0.49f * wide, -0.004f, MOUTH_SHADE},
        LathePoint{0.0f, -0.004f, MOUTH_SHADE}};
    draft.addLathe(to, way, mouth, cycle.pieces(24, 8), metal(Metal::SCORCHED));
    if (cycle.m_detail.m_hasMarks) {
        const std::array strap{cut(0.665f, 1.045f), cut(0.60f, 1.045f)};
        Pod(strap).addTo(draft, {.m_along = 1, .m_around = cycle.pieces(24, 8), .m_dress = metal(Metal::BLACK)});
        const std::array ring{cut(0.200f, 1.03f), cut(0.165f, 1.03f)};
        Pod(ring).addTo(draft, {.m_along = 1, .m_around = cycle.pieces(24, 8), .m_dress = metal(Metal::ALUMINIUM)});
    }
}

void addChain(
    MeshDraft& draft,
    const Vec3& front,
    float frontRadius,
    const Vec3& rear,
    float rearRadius,
    const CycleDraft& cycle,
    const std::optional<Jockeys>& jockeys) {
    struct Link {
        Vec3 m_middle{};
        Vec3 m_out{};
        float m_along = 0.0f;
    };
    const bool isBicycle = cycle.m_frame.m_style == BodyStyle::BICYCLE;
    const float wide = isBicycle ? 0.0032f : 0.0085f;
    const float high = isBicycle ? 0.0042f : 0.0082f;
    const Vec3 apart{0.0f, front.y - rear.y, front.z - rear.z};
    const float away = std::atan2(apart.y, apart.z);
    const float lean = std::asin(std::clamp((rearRadius - frontRadius) / length(apart), -1.0f, 1.0f));
    const std::size_t steps = cycle.pieces(14, 3);
    std::vector<Link> links;
    const auto addArc = [&](const Vec3& middle, float radius, float from, float to, float side = 1.0f) {
        for (const float angle : evenly(from, to, steps)) {
            const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
            const Vec3 point = middle + out * radius;
            const float along = links.empty() ? 0.0f : links.back().m_along + length(point - links.back().m_middle);
            links.push_back({point, out * side, along});
        }
    };
    const float quarter = 0.25f * TURN;
    addArc(front, frontRadius, away + quarter - lean, away - quarter + lean);
    float start = away - quarter + lean;
    if (jockeys) {
        addArc(jockeys->m_lower, jockeys->m_radius, -0.90f * quarter, -1.95f * quarter);
        addArc(jockeys->m_upper, jockeys->m_radius, -0.10f * quarter, 0.45f * quarter, -1.0f);
        start = -0.55f * quarter;
    }
    addArc(rear, rearRadius, start, away - 3.0f * quarter - lean);
    links.push_back({links.front().m_middle, links.front().m_out, 0.0f});
    links.back().m_along =
        links[links.size() - 2].m_along + length(links.back().m_middle - links[links.size() - 2].m_middle);
    const auto stations = evenly(0.0f, static_cast<float>(links.size() - 1), links.size() - 1);
    const auto addFace = [&](const Vec3& normalAcross, float normalOut, const auto& offset) {
        const auto surface = [&](float station, float across) {
            const Link& link = links[static_cast<std::size_t>(std::lround(station))];
            const auto [side, up] = offset(across);
            return SheetPoint{
                link.m_middle + Vec3{side * wide, 0.0f, 0.0f} + link.m_out * (up * high),
                normalAcross + link.m_out * normalOut,
                {link.m_along, across},
                0.8f};
        };
        draft.add(Sheet{stations, std::array{-1.0f, 1.0f}, surface}, metal(Metal::CHAIN));
    };
    using Offset = std::array<float, 2>;
    addFace({1.0f, 0.0f, 0.0f}, 0.0f, [](float across) { return Offset{1.0f, across}; });
    addFace({-1.0f, 0.0f, 0.0f}, 0.0f, [](float across) { return Offset{-1.0f, across}; });
    addFace({}, 1.0f, [](float across) { return Offset{across, 1.0f}; });
    addFace({}, -1.0f, [](float across) { return Offset{across, -1.0f}; });
}

void addCase(MeshDraft& draft, const Vec3& middle, const Vec3& half, const CycleDraft& cycle, Dress lower, Dress lid) {
    const std::size_t steps = cycle.m_detail.m_isFar ? 0 : cycle.pieces(3, 1);
    const float rounding = steps == 0 ? 0.0f : 0.028f;
    const float seam = 0.62f;
    draft.addBox(
        middle - Vec3{0.0f, (1.0f - seam) * half.y, 0.0f}, {half.x, seam * half.y, half.z}, rounding, steps, lower);
    draft.addBox(
        middle + Vec3{0.0f, seam * half.y + 0.003f, 0.0f},
        {half.x + 0.004f, (1.0f - seam) * half.y, half.z + 0.004f},
        rounding,
        steps,
        lid);
    if (cycle.m_detail.m_hasMarks) {
        const float inset = 0.006f;
        draft.addBox(
            middle + Vec3{0.0f, (2.0f * seam - 1.0f) * half.y, 0.0f},
            {half.x - inset, 0.030f, half.z - inset},
            rounding,
            steps,
            {Finish::TRIM});
        draft.addBox(
            middle + Vec3{0.0f, (2.0f * seam - 1.0f) * half.y, -half.z - 0.004f},
            {0.022f, 0.022f, 0.005f},
            0.004f,
            1,
            {Finish::STEEL});
    }
}

void addLuggage(CycleDraft& cycle, const Vec3& front, const Vec3& rear, const Vec3& foot, float halfWide) {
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
        addRod(side, {halfWide, top, rear.z + 0.07f}, foot, {0.006f, 0.006f}, sides, {Finish::TRIM});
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
                middle + Vec3{0.0f, 0.55f * half.y, -0.032f - half.z},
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
                {halfWide + half.x + 0.006f, top - half.y - 0.01f, middle.z - 0.04f},
                half,
                cycle,
                {Finish::TRIM},
                {isBicycle ? Finish::SEAT : Finish::PAINT});
        });
    }
}

}  // namespace MakersDozen::Vehicles
