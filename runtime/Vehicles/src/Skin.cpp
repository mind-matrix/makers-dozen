#include "Skin.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "Spline.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// How far apart the points are whose difference gives a direction, in lines or points.
constexpr float STEP = 0.01f;
/// How far from the middle a point may be that counts as in it, in metres.
constexpr float MIDDLE = 1.0e-4f;

Vec3 mirroredPoint(const Vec3& point) {
    return {-point.x, point.y, point.z};
}

}  // namespace

Skin::Skin(std::vector<SkinLine> lines) : m_lines(std::move(lines)) {
}

bool Skin::isMiddle(std::size_t line) const {
    return std::ranges::all_of(m_lines[line].m_points, [](const Vec3& point) { return std::abs(point.x) < MIDDLE; });
}

std::vector<Skin::Band> Skin::bands() const {
    std::vector<Band> bands;
    std::size_t first = 0;
    for (std::size_t line = 1; line < m_lines.size(); ++line) {
        if (m_lines[line].m_isCrease || line + 1 == m_lines.size()) {
            bands.push_back({first, line});
            first = line;
        }
    }
    return bands;
}

Vec3 Skin::onLine(std::ptrdiff_t line, float along, const Band& band) const {
    const auto first = static_cast<std::ptrdiff_t>(band.m_first);
    const auto last = static_cast<std::ptrdiff_t>(band.m_last);
    if (line < first && first == 0 && isMiddle(0)) {
        return mirroredPoint(onLine(-line, along, band));
    }
    if (line > last && band.m_last + 1 == m_lines.size() && isMiddle(band.m_last)) {
        return mirroredPoint(onLine(2 * last - line, along, band));
    }
    if (line < first) {
        return onLine(first, along, band) * 2.0f - onLine(std::min(2 * first - line, last), along, band);
    }
    if (line > last) {
        return onLine(last, along, band) * 2.0f - onLine(std::max(2 * last - line, first), along, band);
    }
    const std::vector<Vec3>& points = m_lines[static_cast<std::size_t>(line)].m_points;
    const auto count = static_cast<std::ptrdiff_t>(points.size());
    const auto index = std::clamp(static_cast<std::ptrdiff_t>(std::floor(along)), std::ptrdiff_t{0}, count - 2);
    const auto pointAt = [&](std::ptrdiff_t at) {
        return points[static_cast<std::size_t>(std::clamp(at, std::ptrdiff_t{0}, count - 1))];
    };
    return splineAt(
        std::array{pointAt(index - 1), pointAt(index), pointAt(index + 1), pointAt(index + 2)},
        along - static_cast<float>(index));
}

Vec3 Skin::pointAt(float across, float along, const Band& band) const {
    const auto line = std::clamp(
        static_cast<std::ptrdiff_t>(std::floor(across)),
        static_cast<std::ptrdiff_t>(band.m_first) - 1,
        static_cast<std::ptrdiff_t>(band.m_last));
    return splineAt(
        std::array{
            onLine(line - 1, along, band),
            onLine(line, along, band),
            onLine(line + 1, along, band),
            onLine(line + 2, along, band)},
        across - static_cast<float>(line));
}

SheetPoint Skin::at(float across, float along, const Band& band) const {
    const auto end = static_cast<float>(m_lines.front().m_points.size() - 1);
    const Vec3 point = pointAt(across, along, band);
    const Vec3 down = pointAt(across + STEP, along, band) - pointAt(across - STEP, along, band);
    Vec3 facing;
    for (float reach = STEP; reach < 1.0f && lengthSquared(facing) < 1.0e-16f; reach *= 6.0f) {
        const float inside = std::clamp(along, reach, end - reach);
        const Vec3 ahead = pointAt(across, inside + reach, band) - pointAt(across, inside - reach, band);
        const Vec3 way =
            reach > STEP ? pointAt(across + reach, inside, band) - pointAt(across - reach, inside, band) : down;
        facing = cross(ahead, way);
    }
    return {.m_position = point, .m_normal = normalize(facing)};
}

SheetPoint Skin::at(float across, float along) const {
    const std::vector<Band> all = bands();
    const auto band = std::ranges::find_if(
        all, [&](const Band& candidate) { return across <= static_cast<float>(candidate.m_last); });
    return at(across, along, band == all.end() ? all.back() : *band);
}

void Skin::addTo(MeshDraft& draft, const SkinMesh& mesh) const {
    const auto end = static_cast<float>(m_lines.front().m_points.size() - 1);
    const std::vector<float> columns = evenly(0.0f, end, mesh.m_along);
    for (const Band& band : bands()) {
        const std::size_t lines = band.m_last - band.m_first;
        Sheet sheet{
            columns,
            evenly(static_cast<float>(band.m_first), static_cast<float>(band.m_last), lines * mesh.m_across),
            [&](float along, float across) {
                SheetPoint point = at(across, along, band);
                point.m_shade = mesh.m_shade;
                return point;
            }};
        draft.add(sheet, mesh.m_dress);
        if (mesh.m_thickness <= 0.0f) {
            continue;
        }
        for (const SheetSide side : {SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
            draft.addFlange(sheet.border(side), mesh.m_thickness, mesh.m_dress);
        }
        if (band.m_first == 0 && !isMiddle(0)) {
            draft.addFlange(sheet.border(SheetSide::FIRST_ROW), mesh.m_thickness, mesh.m_dress);
        }
        if (band.m_last + 1 == m_lines.size() && !isMiddle(band.m_last)) {
            draft.addFlange(sheet.border(SheetSide::LAST_ROW), mesh.m_thickness, mesh.m_dress);
        }
        sheet.lift(-mesh.m_thickness);
        sheet = sheet.turned();
        sheet.setShade(0.6f * mesh.m_shade);
        draft.add(sheet, mesh.m_inside);
    }
}

}  // namespace MakersDozen::Vehicles
