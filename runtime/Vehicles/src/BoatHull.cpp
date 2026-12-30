#include "BoatHull.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

/// How far apart the points are whose difference gives a direction, as a share of the hull.
constexpr float STEP = 0.004f;
constexpr float WATER_DENSITY = 1000.0f;
/// How upright a piece of the bottom may be that still counts for floating.
constexpr float STEEPEST = 0.03f;

/// The value at `around` of a curve with a corner at half of it.
float cornered(const std::array<float, 3>& values, float around) {
    return around < 0.5f ? std::lerp(values[0], values[1], 2.0f * around)
                         : std::lerp(values[1], values[2], 2.0f * around - 1.0f);
}

/// The value at `around` of the conic from the first to the last value that heads for the middle one at both ends.
float rounded(const std::array<float, 3>& values, float around, float fullness) {
    const float before = (1.0f - around) * (1.0f - around);
    const float between = 2.0f * fullness * around * (1.0f - around);
    const float after = around * around;
    return (before * values[0] + between * values[1] + after * values[2]) / (before + between + after);
}

}  // namespace

BoatHull::BoatHull(const HullLines& lines) : m_lines(lines) {
}

void BoatHull::lift(float height) noexcept {
    m_lift += height;
}

Vec3 BoatHull::at(float along, float around) const {
    const std::array widths{m_lines.m_sheerWidth.at(along), m_lines.m_chineWidth.at(along), 0.0f};
    const std::array heights{
        m_lines.m_sheerHeight.at(along), m_lines.m_chineHeight.at(along), m_lines.m_keelHeight.at(along)};
    const float stern = rounded(m_lines.m_stern, around, 1.0f);
    const float stem = rounded(m_lines.m_stem, around, 1.0f);
    const float place = std::lerp(stern, stem, along);
    if (m_lines.m_bilge == Bilge::ROUND) {
        const float width = rounded(widths, around, m_lines.m_fullness);
        const float height = rounded(heights, around, m_lines.m_fullness);
        return {m_lines.m_aside + width, m_lift + height, place};
    }
    const float side = std::clamp(2.0f * around, 0.0f, 1.0f);
    const float bulge = 4.0f * side * (1.0f - side) * m_lines.m_bulge * std::min(4.0f * (1.0f - along), 1.0f);
    return {m_lines.m_aside + cornered(widths, around) + bulge, m_lift + cornered(heights, around), place};
}

SheetPoint BoatHull::faceAt(float along, float around) const {
    const bool isBottom = m_lines.m_bilge == Bilge::HARD && around > 0.5f;
    const float least = isBottom ? 0.5f + STEP : 0.0f;
    const float most = m_lines.m_bilge == Bilge::HARD && !isBottom ? 0.5f - STEP : 1.0f;
    const Vec3 ahead = at(std::min(along + STEP, 1.0f), around) - at(std::max(along - STEP, 0.0f), around);
    const Vec3 down =
        at(along, std::clamp(around + STEP, least, most)) - at(along, std::clamp(around - STEP, least, most));
    return {.m_position = at(along, around), .m_normal = normalize(cross(ahead, down))};
}

Vec3 BoatHull::sheer(float along) const {
    return at(along, 0.0f);
}

float BoatHull::shareAt(float place) const noexcept {
    return std::clamp((place - m_lines.m_stern[0]) / (m_lines.m_stem[0] - m_lines.m_stern[0]), 0.0f, 1.0f);
}

float BoatHull::halfWidthAt(float height, float place) const {
    constexpr int STEPS = 32;
    const auto pointAt = [&](float around) {
        const float stern = rounded(m_lines.m_stern, around, 1.0f);
        const float along = (place - stern) / (rounded(m_lines.m_stem, around, 1.0f) - stern);
        const Vec3 point = at(std::clamp(along, 0.0f, 1.0f), around);
        return Vec3{along < 0.0f || along > 1.0f ? 0.0f : point.x - m_lines.m_aside, point.y, place};
    };
    Vec3 above = pointAt(0.0f);
    if (height >= above.y) {
        return above.x;
    }
    for (int step = 1; step <= STEPS; ++step) {
        const Vec3 below = pointAt(static_cast<float>(step) / STEPS);
        if (below.y <= height) {
            const float share = (above.y - height) / std::max(above.y - below.y, 1.0e-6f);
            return std::lerp(above.x, below.x, share);
        }
        above = below;
    }
    return 0.0f;
}

Vec2 BoatHull::within(const Vec2& at, float height, float gap) const {
    constexpr int HALVINGS = 12;
    constexpr float NARROWEST = 0.06f;
    const float least = std::min(std::abs(at.x), NARROWEST) + gap;
    float place = at.y;
    if (halfWidthAt(height, place) < least) {
        float in = 0.0f;
        for (int halving = 0; halving < HALVINGS; ++halving) {
            const float middle = 0.5f * (in + place);
            (halfWidthAt(height, middle) < least ? place : in) = middle;
        }
        place = in;
    }
    const float half = std::max(halfWidthAt(height, place) - gap, 0.0f);
    return {std::clamp(at.x, -half, half), place};
}

float BoatHull::bottomAt(float aside, float place) const {
    constexpr int HALVINGS = 14;
    float low = m_lift + m_lines.m_keelHeight.at(shareAt(place));
    float high = sheer(shareAt(place)).y;
    for (int halving = 0; halving < HALVINGS; ++halving) {
        const float middle = 0.5f * (low + high);
        (halfWidthAt(middle, place) < aside ? low : high) = middle;
    }
    return high;
}

float BoatHull::aside() const noexcept {
    return m_lines.m_aside;
}

void BoatHull::addSides(MeshDraft& draft, const HullMesh& mesh) const {
    MeshDraft side;
    const std::vector<float> columns = evenly(0.0f, 1.0f, mesh.m_along);
    const auto addBand = [&](float first, float last, std::size_t rows) {
        const Sheet sheet{
            columns, evenly(first, last, rows), [&](float along, float around) {
                const float inward =
                    m_lines.m_bilge == Bilge::HARD ? std::clamp(around, first + STEP, last - STEP) : around;
                SheetPoint point = faceAt(along, inward);
                const float share = (around - mesh.m_first) / (mesh.m_last - mesh.m_first);
                const Vec3 place = at(along, around);
                point.m_position = place + point.m_normal * std::lerp(mesh.m_proud[0], mesh.m_proud[1], share);
                point.m_place = {place.z, (around - mesh.m_first) * 1.2f};
                point.m_shade = mesh.m_shade;
                return point;
            }};
        side.add(sheet, mesh.m_dress);
    };
    if (m_lines.m_bilge == Bilge::HARD && mesh.m_first < 0.5f && mesh.m_last > 0.5f) {
        const std::size_t half = std::max(mesh.m_around / 2, std::size_t{1});
        addBand(mesh.m_first, 0.5f, half);
        addBand(0.5f, mesh.m_last, half);
    } else {
        addBand(mesh.m_first, mesh.m_last, mesh.m_around);
    }
    if (m_lines.m_aside == 0.0f) {
        draft.append(side);
        draft.appendMirrored(side);
        return;
    }
    side.place({}, {-m_lines.m_aside, 0.0f, 0.0f});
    MeshDraft hull;
    hull.append(side);
    hull.appendMirrored(side);
    hull.place({}, {m_lines.m_aside, 0.0f, 0.0f});
    draft.append(hull);
}

void BoatHull::addStern(MeshDraft& draft, std::size_t around, Dress dress) const {
    std::vector<Vec3> left;
    std::vector<Vec3> right;
    for (const float place : evenly(0.0f, 1.0f, around)) {
        left.push_back(at(0.0f, place));
        right.push_back({2.0f * m_lines.m_aside - left.back().x, left.back().y, left.back().z});
    }
    draft.addStrip(left, right, {0.0f, 0.0f, -1.0f}, dress);
}

void BoatHull::addStem(MeshDraft& draft, std::size_t around, Dress dress) const {
    std::vector<Vec3> left;
    std::vector<Vec3> right;
    for (const float place : evenly(0.0f, 1.0f, around)) {
        left.push_back(at(1.0f, place));
        right.push_back({2.0f * m_lines.m_aside - left.back().x, left.back().y, left.back().z});
    }
    draft.addStrip(left, right, {0.0f, 0.0f, 1.0f}, dress);
}

Vec3 BoatHull::inside(float along, float around, float thickness) const {
    const SheetPoint outside = faceAt(along, around);
    Vec3 point = outside.m_position - outside.m_normal * thickness;
    point.x = std::max(point.x, m_lines.m_aside);
    return point;
}

void BoatHull::addLining(MeshDraft& draft, const HullLining& lining) const {
    const std::vector<float> columns = evenly(lining.m_rear, lining.m_front, lining.m_along);
    const auto footAt = [&](float along) {
        constexpr int HALVINGS = 14;
        float above = 0.0f;
        float below = 1.0f;
        for (int halving = 0; halving < HALVINGS; ++halving) {
            const float middle = 0.5f * (above + below);
            (inside(along, middle, lining.m_thickness).y > lining.m_floor ? above : below) = middle;
        }
        return above;
    };
    std::vector<float> feet;
    for (const float along : columns) {
        feet.push_back(footAt(along));
    }
    const auto footOf = [&](float along) {
        const float share = (along - lining.m_rear) / (lining.m_front - lining.m_rear);
        const auto index = static_cast<std::size_t>(std::lround(share * static_cast<float>(lining.m_along)));
        return feet[std::min(index, feet.size() - 1)];
    };
    MeshDraft side;
    const Sheet wall{columns, evenly(0.0f, 1.0f, lining.m_around), [&](float along, float down) {
                         const float around = down * footOf(along);
                         SheetPoint point = faceAt(along, around);
                         point.m_position = inside(along, around, lining.m_thickness);
                         point.m_normal = point.m_normal * -1.0f;
                         point.m_place = {point.m_position.z, down * 0.6f};
                         point.m_shade = 1.0f - 0.45f * down;
                         return point;
                     }};
    side.add(wall, lining.m_sides);
    const Sheet floor{columns, evenly(0.0f, 1.0f, 2), [&](float along, float inwards) {
                          Vec3 point = inside(along, footOf(along), lining.m_thickness);
                          point.x = std::lerp(point.x, m_lines.m_aside, inwards);
                          point.y = std::max(point.y, lining.m_floor);
                          return SheetPoint{
                              .m_position = point,
                              .m_normal = {0.0f, 1.0f, 0.0f},
                              .m_place = {point.z, point.x},
                              .m_shade = 0.55f + 0.20f * inwards};
                      }};
    side.add(floor, lining.m_bottom);
    draft.append(side);
    draft.appendMirrored(side);
    for (const bool isFront : {false, true}) {
        const float along = isFront ? lining.m_front : lining.m_rear;
        const float foot = isFront ? feet.back() : feet.front();
        std::vector<Vec3> left;
        std::vector<Vec3> right;
        for (const float down : evenly(0.0f, 1.0f, lining.m_around)) {
            left.push_back(inside(along, down * foot, lining.m_thickness));
            right.push_back({2.0f * m_lines.m_aside - left.back().x, left.back().y, left.back().z});
        }
        draft.addStrip(left, right, {0.0f, 0.0f, isFront ? -1.0f : 1.0f}, lining.m_sides, 0.75f);
    }
}

void BoatHull::addPatches(std::vector<HullPatch>& patches, std::size_t along, std::size_t around) const {
    const float ahead = 1.0f / static_cast<float>(along);
    const float down = 1.0f / static_cast<float>(around);
    for (std::size_t column = 0; column < along; ++column) {
        for (std::size_t row = 0; row < around; ++row) {
            const float from = ahead * static_cast<float>(column);
            const float top = down * static_cast<float>(row);
            const Vec3 first = at(from + ahead, top + down) - at(from, top);
            const Vec3 second = at(from, top + down) - at(from + ahead, top);
            const Vec3 facing = cross(first, second) * 0.5f;
            const float size = length(facing);
            if (size <= 0.0f || std::abs(facing.y) < STEEPEST * size) {
                continue;
            }
            const float middle = from + 0.5f * ahead;
            HullPatch patch{
                .m_middle = at(middle, top + 0.5f * down),
                .m_normal = facing * ((facing.y < 0.0f ? 1.0f : -1.0f) / size),
                .m_area = std::abs(facing.y),
                .m_height = 0.0f};
            patch.m_height = sheer(shareAt(patch.m_middle.z)).y - patch.m_middle.y;
            if (patch.m_height <= 0.0f) {
                continue;
            }
            patches.push_back(patch);
            patch.m_middle.x = 2.0f * m_lines.m_aside - patch.m_middle.x;
            patch.m_normal.x = -patch.m_normal.x;
            patches.push_back(patch);
        }
    }
}

HullRoom BoatHull::room(float inset) const {
    HullRoom room{
        .m_rear = m_lines.m_stern[0] + inset, .m_front = m_lines.m_stem[0] - inset, .m_bottom = 0.0f, .m_top = 0.0f};
    float lowest = sheer(0.5f).y;
    float highest = lowest;
    for (const float along : evenly(0.0f, 1.0f, 16)) {
        lowest = std::min(lowest, at(along, 1.0f).y);
        highest = std::max(highest, sheer(along).y);
    }
    room.m_bottom = lowest;
    room.m_top = highest;
    constexpr float OUTSIDE = -0.1f;
    const auto placeOf = [&](std::size_t place) {
        const float share = static_cast<float>(place) / static_cast<float>(HullRoom::PLACES - 1);
        return std::lerp(room.m_rear, room.m_front, share);
    };
    const auto upOf = [&](std::size_t height) {
        const float share = static_cast<float>(height) / static_cast<float>(HullRoom::HEIGHTS - 1);
        return std::lerp(room.m_bottom, room.m_top, share);
    };
    const auto beyond = [&](float up, float place, float inner) {
        constexpr int HALVINGS = 12;
        float out = place;
        float in = inner;
        for (int halving = 0; halving < HALVINGS; ++halving) {
            const float middle = 0.5f * (out + in);
            (halfWidthAt(up, middle) > inset ? in : out) = middle;
        }
        const float share = std::abs(place - in) / std::max(std::abs(in - inner), 1.0e-3f);
        return -std::min((halfWidthAt(up, inner) - inset) * share, 0.5f);
    };
    for (std::size_t height = 0; height < HullRoom::HEIGHTS; ++height) {
        const float up = upOf(height);
        std::array<float, HullRoom::PLACES> widths{};
        for (std::size_t place = 0; place < widths.size(); ++place) {
            widths[place] = halfWidthAt(up, placeOf(place)) - inset;
        }
        for (std::size_t place = 0; place < widths.size(); ++place) {
            float width = widths[place];
            if (width <= 0.0f) {
                width = OUTSIDE;
                if (place + 1 < widths.size() && widths[place + 1] > 0.0f) {
                    width = beyond(up, placeOf(place), placeOf(place + 1));
                } else if (place > 0 && widths[place - 1] > 0.0f) {
                    width = beyond(up, placeOf(place), placeOf(place - 1));
                }
            }
            room.m_halfWidths[place][height] = width;
        }
    }
    return room;
}

float waterlineOf(std::span<const HullPatch> patches, float load) {
    float low = 0.0f;
    float high = 0.0f;
    for (const HullPatch& patch : patches) {
        low = std::min(low, patch.m_middle.y);
        high = std::max(high, patch.m_middle.y + patch.m_height);
    }
    constexpr int HALVINGS = 24;
    for (int halving = 0; halving < HALVINGS; ++halving) {
        const float level = 0.5f * (low + high);
        float carried = 0.0f;
        for (const HullPatch& patch : patches) {
            carried += WATER_DENSITY * patch.m_area * std::clamp(level - patch.m_middle.y, 0.0f, patch.m_height);
        }
        (carried < load ? low : high) = level;
    }
    return high;
}

Vec3 buoyancyOf(std::span<const HullPatch> patches, float level) {
    Vec3 sum;
    float whole = 0.0f;
    for (const HullPatch& patch : patches) {
        const float depth = std::clamp(level - patch.m_middle.y, 0.0f, patch.m_height);
        const float volume = patch.m_area * depth;
        sum += (patch.m_middle + Vec3{0.0f, 0.5f * depth, 0.0f}) * volume;
        whole += volume;
    }
    return whole > 0.0f ? sum * (1.0f / whole) : sum;
}

}  // namespace MakersDozen::Vehicles
