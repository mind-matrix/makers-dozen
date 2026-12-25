#include "MakersDozen/Creator/PatternFit.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Creator {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

/// How often every point moves, and how far beyond its goal each time, which reaches evenness in fewer passes.
constexpr int PASSES = 40;
constexpr float OVERSHOOT = 1.7f;
/// The length, in metres, below which all points count as equally near.
constexpr float SHORTEST = 1.0e-4f;
/// Keeps the share of a corner finite that is as good as straight.
constexpr float LEAST_OPEN = 0.01f;

[[nodiscard]] Vec2 pairAt(std::span<const float> values, std::size_t index) {
    return {values[index * 2], values[index * 2 + 1]};
}

}  // namespace

std::optional<PatternFit> PatternFit::create(const ArrayFile& file, std::size_t cageSize, std::size_t renderSize) {
    const auto vertices = file.array<std::uint16_t>("patternVertices");
    const auto places = file.array<float>("patternPlaces");
    const auto beside = file.array<std::uint16_t>("patternBeside");
    const auto holds = file.array<std::uint8_t>("patternHolds");
    const auto ways = file.array<float>("patternWays");
    const auto leans = file.array<float>("patternLeans");
    const auto means = file.array<std::uint16_t>("renderPattern");
    const std::size_t count = vertices.size();
    const auto isPoint = [&](std::uint16_t point) { return point < count; };
    if (count == 0 || places.size() != count * 2 || beside.size() != count * BESIDE || holds.size() != count ||
        ways.size() != count * 2 || leans.size() != count * 2 || means.size() != renderSize * BESIDE ||
        !std::ranges::all_of(vertices, [&](std::uint16_t vertex) { return vertex < cageSize; }) ||
        !std::ranges::all_of(beside, isPoint) || !std::ranges::all_of(means, isPoint) ||
        !std::ranges::all_of(holds, [](std::uint8_t hold) { return hold < static_cast<std::uint8_t>(Hold::COUNT); })) {
        return std::nullopt;
    }
    PatternFit fit;
    fit.m_points.resize(count);
    for (std::size_t index = 0; index < count; ++index) {
        Point& point = fit.m_points[index];
        point = {
            .m_vertex = vertices[index],
            .m_hold = static_cast<Hold>(holds[index]),
            .m_place = pairAt(places, index),
            .m_way = pairAt(ways, index),
            .m_lean = pairAt(leans, index)};
        std::ranges::copy(beside.subspan(index * BESIDE, BESIDE), point.m_beside.begin());
    }
    fit.m_means.resize(renderSize);
    for (std::size_t vertex = 0; vertex < renderSize; ++vertex) {
        std::ranges::copy(means.subspan(vertex * BESIDE, BESIDE), fit.m_means[vertex].begin());
    }
    return fit;
}

std::array<float, PatternFit::BESIDE> PatternFit::sharesOf(const Point& point, std::span<const Vec3> cage) const {
    std::array<Vec3, BESIDE> apart{};
    std::array<float, BESIDE> lengths{};
    for (std::size_t side = 0; side < BESIDE; ++side) {
        apart[side] = cage[m_points[point.m_beside[side]].m_vertex] - cage[point.m_vertex];
        lengths[side] = std::max(length(apart[side]), SHORTEST);
    }
    std::array<float, BESIDE> shares{};
    float sum = 0.0f;
    const std::size_t corners = point.m_hold == Hold::SLIDES ? BESIDE - 1 : BESIDE;
    for (std::size_t side = 0; side < corners; ++side) {
        const std::size_t next = (side + 1) % BESIDE;
        if (point.m_beside[side] == point.m_beside[next]) {
            continue;
        }
        const float cosine = dot(apart[side], apart[next]) / (lengths[side] * lengths[next]);
        const float half = std::sqrt(std::max(1.0f - cosine, 0.0f) / std::max(1.0f + cosine, LEAST_OPEN));
        shares[side] += half / lengths[side];
        shares[next] += half / lengths[next];
        sum += half / lengths[side] + half / lengths[next];
    }
    for (float& share : shares) {
        share /= std::max(sum, SHORTEST);
    }
    return shares;
}

std::vector<Vec2> PatternFit::lay(std::span<const Vec3> cage) const {
    std::vector<std::array<float, BESIDE>> shares(m_points.size());
    std::vector<Vec2> places(m_points.size());
    for (std::size_t index = 0; index < m_points.size(); ++index) {
        places[index] = m_points[index].m_place;
        shares[index] = sharesOf(m_points[index], cage);
    }
    for (int pass = 0; pass < PASSES; ++pass) {
        for (std::size_t index = 0; index < m_points.size(); ++index) {
            const Point& point = m_points[index];
            if (point.m_hold == Hold::FIXED) {
                continue;
            }
            Vec2 goal = point.m_lean;
            for (std::size_t side = 0; side < BESIDE; ++side) {
                const Vec2 beside = places[point.m_beside[side]];
                goal.x += beside.x * shares[index][side];
                goal.y += beside.y * shares[index][side];
            }
            Vec2 step{(goal.x - places[index].x) * OVERSHOOT, (goal.y - places[index].y) * OVERSHOOT};
            if (point.m_hold == Hold::SLIDES) {
                const float along = step.x * point.m_way.x + step.y * point.m_way.y;
                step = {point.m_way.x * along, point.m_way.y * along};
            }
            places[index] = {places[index].x + step.x, places[index].y + step.y};
        }
    }
    std::vector<Vec2> laid(m_means.size());
    std::ranges::transform(m_means, laid.begin(), [&](const std::array<std::uint16_t, BESIDE>& points) {
        Vec2 mean;
        for (const std::uint16_t point : points) {
            mean.x += places[point].x / static_cast<float>(BESIDE);
            mean.y += places[point].y / static_cast<float>(BESIDE);
        }
        return Vec2{std::clamp(mean.x, 0.0f, 1.0f), std::clamp(mean.y, 0.0f, 1.0f)};
    });
    return laid;
}

}  // namespace MakersDozen::Creator
