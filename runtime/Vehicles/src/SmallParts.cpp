#include "SmallParts.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "Loft.h"
#include "Spline.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;

}  // namespace

CutoutMesh cutoutMesh(const ShapeDetail& detail, Dress dress, float thickness, float bevel) noexcept {
    CutoutMesh mesh{.m_thickness = thickness, .m_bevel = bevel, .m_outside = dress};
    if (detail.m_isFar) {
        mesh.m_cell = 0.40f;
        mesh.m_turn = 0.0f;
        mesh.m_thickness = 0.0f;
        mesh.m_bevel = 0.0f;
        mesh.m_hasBack = false;
    } else if (!detail.m_hasMarks) {
        mesh.m_cell = 0.24f;
        mesh.m_turn = 1.6f;
        mesh.m_bevel = 0.0f;
    } else if (!detail.m_hasTrifles) {
        mesh.m_cell = 0.12f;
        mesh.m_turn = 0.75f;
    } else {
        mesh.m_cell = 0.055f;
        mesh.m_turn = 0.32f;
    }
    return mesh;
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

void addBolt(MeshDraft& draft, const ShapeDetail& detail, const Vec3& at, const Vec3& way, float radius, Dress dress) {
    if (!detail.m_hasTrifles) {
        return;
    }
    const std::array outline{
        LathePoint{radius, -0.4f * radius, 0.7f},
        LathePoint{0.88f * radius, 0.7f * radius},
        LathePoint{0.0f, 0.7f * radius}};
    draft.addLathe(at, way, outline, 6, dress);
}

void addPlate(
    MeshDraft& draft,
    const ShapeDetail& detail,
    const Vec3& middle,
    const Outline& outline,
    std::span<const Outline> holes,
    float thick,
    Dress dress,
    float bevel) {
    CutoutMesh mesh = cutoutMesh(detail, dress, thick, bevel);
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
    const ShapeDetail& detail,
    std::initializer_list<Vec3> points,
    float radius,
    Dress dress) {
    if (detail.m_hasTrifles) {
        draft.addTube(smoothLine(points, 5), radius, 5, dress);
    }
}

Outline rectangleOf(const Vec2& least, const Vec2& most, float round) {
    return {{least.x, least.y, round}, {most.x, least.y, round}, {most.x, most.y, round}, {least.x, most.y, round}};
}

void addSlab(
    MeshDraft& draft,
    const ShapeDetail& detail,
    const Outline& outline,
    float top,
    float thick,
    Dress dress,
    float bevel,
    std::span<const Outline> holes) {
    CutoutMesh mesh = cutoutMesh(detail, dress, thick, bevel);
    mesh.m_cell = 1.0f;
    mesh.m_inside = dress;
    mesh.m_hasBack = false;
    addCutout(draft, outline, holes, mesh, [&](const Vec2& place) { return Vec3{place.x, top, place.y}; });
}

void addHose(
    MeshDraft& draft,
    const ShapeDetail& detail,
    std::initializer_list<Vec3> points,
    float radius,
    HoseKind kind,
    Dress dress) {
    constexpr float FOLD = 0.0065f;
    constexpr float FOLD_DEPTH = 0.12f;
    constexpr float CLAMP = 0.007f;
    const std::size_t sides = detail.pieces(12, 5);
    std::vector<Vec3> path = smoothLine(points, detail.pieces(8, 2));
    if (kind == HoseKind::RIBBED && detail.m_hasTrifles) {
        std::vector<Vec3> folds{path.front()};
        float left = FOLD;
        for (std::size_t index = 0; index + 1 < path.size(); ++index) {
            const float whole = length(path[index + 1] - path[index]);
            for (; left < whole; left += FOLD) {
                folds.push_back(lerp(path[index], path[index + 1], left / whole));
            }
            left -= whole;
        }
        std::vector<float> radii;
        for (std::size_t index = 0; index < folds.size(); ++index) {
            radii.push_back(radius * (index % 2 == 0 ? 1.0f - FOLD_DEPTH : 1.0f + FOLD_DEPTH));
        }
        draft.addTube(folds, radii, sides, dress);
    } else {
        draft.addTube(path, radius, sides, dress);
    }
    if (!detail.m_hasTrifles) {
        return;
    }
    for (const auto& [end, next] : {std::pair(path.front(), path[1]), std::pair(path.back(), path[path.size() - 2])}) {
        const Vec3 way = normalize(next - end);
        const float wide = radius * (kind == HoseKind::RIBBED ? 1.0f + FOLD_DEPTH : 1.0f) + 0.002f;
        addRod(draft, end + way * CLAMP, end + way * (2.4f * CLAMP), {wide, wide}, sides, metal(Metal::STEEL));
    }
}

void addSpring(
    MeshDraft& draft,
    const Vec3& from,
    const Vec3& to,
    float radius,
    float turns,
    const ShapeDetail& detail,
    Dress dress) {
    if (!detail.m_hasMarks) {
        addRod(draft, from, to, {radius, radius}, detail.pieces(8, 3), dress);
        return;
    }
    const Vec3 way = normalize(to - from);
    const Vec3 side = normalize(cross(way, Vec3{0.0f, 0.0f, 1.0f}));
    const Vec3 other = cross(way, side);
    const std::size_t steps = detail.pieces(static_cast<std::size_t>(14.0f * turns));
    std::vector<Vec3> path;
    for (const float share : evenly(0.0f, 1.0f, steps)) {
        const float angle = TURN * turns * share;
        path.push_back(lerp(from, to, share) + side * (radius * std::cos(angle)) + other * (radius * std::sin(angle)));
    }
    draft.addTube(path, 0.16f * radius + 0.0015f, detail.pieces(6, 4), dress);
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

}  // namespace MakersDozen::Vehicles
