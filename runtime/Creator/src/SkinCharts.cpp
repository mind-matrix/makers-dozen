#include "MakersDozen/Creator/SkinCharts.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::uint16_t BESIDE = 0xFFFF;
/// The least reach over which a stretch is measured, in metres.
constexpr float LEAST_REACH = 0.02f;

Vec2 placeOf(const SkinCharts::Point& point) {
    constexpr float STEP = 1.0f / 32767.0f;
    return {static_cast<float>(point.m_place[0]) * STEP, static_cast<float>(point.m_place[1]) * STEP};
}

Vec2 stretched(const Vec2& way, const Vec3& stretch) {
    return {way.x * stretch.x + way.y * stretch.y, way.x * stretch.y + way.y * stretch.z};
}

Vec3 inverseOf(const Vec3& stretch) {
    const float area = stretch.x * stretch.z - stretch.y * stretch.y;
    return {stretch.z / area, -stretch.y / area, stretch.x / area};
}

/// Whether `starts` begins at 0, never falls and ends at `count`.
bool divides(std::span<const std::uint32_t> starts, std::size_t count) {
    return starts.size() > 1 && starts.front() == 0 && starts.back() == count && std::ranges::is_sorted(starts);
}

}  // namespace

std::unique_ptr<SkinCharts> SkinCharts::create(const ArrayFile& file) {
    const std::span<const std::uint16_t> points = file.array<std::uint16_t>("points");
    const std::span<const std::uint16_t> sources = file.array<std::uint16_t>("pointSources");
    const std::span<const std::uint16_t> corners = file.array<std::uint16_t>("corners");
    const std::span<const std::uint32_t> pointStarts = file.array<std::uint32_t>("pointStarts");
    const std::span<const std::uint32_t> cornerStarts = file.array<std::uint32_t>("cornerStarts");
    const std::span<const std::uint8_t> charts = file.array<std::uint8_t>("placeCharts");
    const std::span<const float> middles = file.array<float>("placeMiddles");
    static_assert(sizeof(Point) == 4 * sizeof(std::uint16_t));
    const bool isWhole =
        divides(pointStarts, points.size() / 4) && divides(cornerStarts, corners.size()) &&
        pointStarts.size() == cornerStarts.size() && sources.size() * 4 == points.size() && corners.size() % 3 == 0 &&
        charts.size() == PLACES && middles.size() == PLACES * 3 &&
        std::ranges::all_of(charts, [&](std::uint8_t chart) { return chart + 1u < cornerStarts.size(); });
    if (!isWhole) {
        JUNK_LOG_ERROR(TAG, "createSkinChartsFailed: reason=arrays");
        return nullptr;
    }
    std::unique_ptr<SkinCharts> read(new SkinCharts());
    read->m_points.resize(points.size() / 4);
    std::memcpy(read->m_points.data(), points.data(), points.size_bytes());
    read->m_sources.assign(sources.begin(), sources.end());
    read->m_corners.reserve(corners.size());
    for (std::size_t chart = 0; chart + 1 < cornerStarts.size(); ++chart) {
        const std::uint32_t first = cornerStarts[chart];
        const std::uint32_t count = cornerStarts[chart + 1] - first;
        read->m_parts.push_back({.m_firstCorner = first, .m_corners = count});
        for (const std::uint16_t corner : corners.subspan(first, count)) {
            if (corner >= pointStarts[chart + 1] - pointStarts[chart]) {
                JUNK_LOG_ERROR(TAG, "createSkinChartsFailed: reason=corner, chart=", chart);
                return nullptr;
            }
            read->m_corners.push_back(pointStarts[chart] + corner);
        }
    }
    std::ranges::copy(charts, read->m_charts.begin());
    for (std::size_t place = 0; place < PLACES; ++place) {
        read->m_middles[place] = {middles[place * 3], middles[place * 3 + 1], middles[place * 3 + 2]};
    }
    return read;
}

std::span<const SkinCharts::Point> SkinCharts::points() const noexcept {
    return m_points;
}

std::span<const std::uint32_t> SkinCharts::corners() const noexcept {
    return m_corners;
}

SkinCharts::Part SkinCharts::chartOf(SkinPlace place) const noexcept {
    return m_parts[m_charts[static_cast<std::size_t>(place)]];
}

Vec3 SkinCharts::stretchAt(const Part& part, const Vec2& middle, float reach, std::span<const Vec3> skin) const {
    Vec3 squares{};
    float covered = 0.0f;
    for (std::size_t at = part.m_firstCorner; at + 2 < part.m_firstCorner + part.m_corners; at += 3) {
        std::array<Vec2, 3> places{};
        std::array<Vec3, 3> points{};
        bool isOnSkin = true;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const std::uint32_t point = m_corners[at + corner];
            places[corner] = placeOf(m_points[point]);
            isOnSkin = isOnSkin && m_sources[point] < skin.size();
            points[corner] = isOnSkin ? skin[m_sources[point]] : Vec3{};
        }
        const Vec2 away = (places[0] + places[1] + places[2]) * (1.0f / 3.0f) - middle;
        const Vec2 a = places[1] - places[0];
        const Vec2 b = places[2] - places[0];
        const float area = std::abs(a.x * b.y - a.y * b.x);
        if (!isOnSkin || area < 1.0e-9f || dot(away, away) > reach * reach) {
            continue;
        }
        const float scale = 1.0f / (a.x * b.y - a.y * b.x);
        const Vec3 one = points[1] - points[0];
        const Vec3 other = points[2] - points[0];
        const Vec3 across = (one * b.y - other * a.y) * scale;
        const Vec3 down = (other * a.x - one * b.x) * scale;
        squares += Vec3{dot(across, across), dot(across, down), dot(down, down)} * area;
        covered += area;
    }
    if (covered <= 0.0f) {
        return {1.0f, 0.0f, 1.0f};
    }
    squares = squares * (1.0f / covered);
    const float size = std::sqrt(std::max(squares.x * squares.z - squares.y * squares.y, 1.0e-6f));
    const float sum = std::sqrt(squares.x + squares.z + 2.0f * size);
    return Vec3{squares.x + size, squares.y, squares.z + size} * (1.0f / sum);
}

LaidMark SkinCharts::laid(const SkinMark& mark, std::span<const Vec3> skin) const {
    const Vec3& middle = m_middles[static_cast<std::size_t>(mark.m_place)];
    const Part part = chartOf(mark.m_place);
    const float cosine = std::cos(middle.z);
    const float sine = std::sin(middle.z);
    const float reach = std::max(mark.m_print.m_size * 0.5f, LEAST_REACH);
    const Vec2 way{
        mark.m_print.m_across * cosine - mark.m_print.m_down * sine,
        mark.m_print.m_across * sine + mark.m_print.m_down * cosine};
    const Vec2 start{middle.x, middle.y};
    LaidMark laid{.m_print = mark.m_print};
    laid.m_middle = start + stretched(way, inverseOf(stretchAt(part, start, reach, skin)));
    laid.m_stretch = stretchAt(part, laid.m_middle, reach, skin);
    laid.m_print.m_across = 0.0f;
    laid.m_print.m_down = 0.0f;
    laid.m_print.m_turn += middle.z * 180.0f / std::numbers::pi_v<float>;
    return laid;
}

}  // namespace MakersDozen::Creator
