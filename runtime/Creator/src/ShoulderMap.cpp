#include "MakersDozen/Creator/ShoulderMap.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float WHOLE = 255.0f;
constexpr std::array<std::string_view, 4> TRUNK{"spine04", "spine03", "spine02", "spine01"};
constexpr std::array<std::string_view, 5> ARM{"clavicle", "shoulder01", "upperarm01", "upperarm02", "lowerarm01"};
/// How far the centre lies under the shoulder joints, in metres, for a body of typical height.
constexpr float CENTRE_UNDER_SHOULDERS = 0.08f;
constexpr float TYPICAL_HEIGHT = 1.7f;
/// How much of a vertex, in 255ths, the shoulders, arms and chest have to move.
constexpr float MOSTLY = 200.0f;
/// How many places are followed that lie in the same direction at rest: the outermost.
constexpr std::size_t PLACES_PER_DIRECTION = 3;
/// Where layers lie over each other, one this much further out, in metres, counts about three times as much.
constexpr float LAYER = 0.006f;
constexpr float TYPICAL_REACH = 0.25f;
/// Places are led out from up to `DEEP` metres inside, and less and less from further in, down to `DEEPEST`; the same
/// as in `HumanHair.slang`.
constexpr float DEEP = 0.07f;
constexpr float DEEPEST = 0.16f;
/// How far outside of the shoulders places no longer need to know which way the surface faces, in metres, and how far
/// apart the directions are that its slope is measured between, as a share of the distance.
constexpr float NEAR = 0.02f;
constexpr float SLOPE_STEP = 0.12f;
constexpr float NOTHING = 1.0e-12f;

}  // namespace

ShoulderMap::ShoulderMap(const BodySpace& space) : m_space(space) {
}

std::unique_ptr<ShoulderMap> ShoulderMap::create(const BodySpace& space) {
    std::unique_ptr<ShoulderMap> map(new ShoulderMap(space));
    std::vector<bool> follows(space.flesh().first(), false);
    bool complete = true;
    const auto find = [&](const std::string& name) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        if (!joint.has_value()) {
            JUNK_LOG_ERROR(TAG, "createShoulderMapFailed: reason=noJoint, joint=", std::string_view(name));
            complete = false;
        }
        return joint.value_or(0);
    };
    for (const std::string_view name : TRUNK) {
        follows[find(std::string(name))] = true;
    }
    for (const std::string_view name : ARM) {
        follows[find(std::string(name) + ".L")] = true;
        follows[find(std::string(name) + ".R")] = true;
    }
    map->m_follows.assign(space.jointCount(), 0.0f);
    for (std::size_t joint = 0; joint < space.jointCount(); ++joint) {
        for (std::size_t bone = 0; bone < follows.size(); ++bone) {
            map->m_follows[joint] += follows[bone] ? space.flesh().shareOf(joint, bone) : 0.0f;
        }
    }
    map->m_shoulders = {find("upperarm01.L"), find("upperarm01.R")};
    map->m_chest = find("spine01");
    map->m_reaches.assign(AROUND * RISES, 0.0f);
    map->m_weights.assign(AROUND * RISES, 0.0f);
    return complete ? std::move(map) : nullptr;
}

void ShoulderMap::dress(const BodyShape& body, const std::vector<bool>& covered, std::span<const WornCloth> clothes) {
    const Vec3 shoulders = (body.m_joints[m_shoulders[0]] + body.m_joints[m_shoulders[1]]) * 0.5f;
    m_restCentre = {
        0.0f,
        shoulders.y - CENTRE_UNDER_SHOULDERS * body.m_height / TYPICAL_HEIGHT,
        body.m_joints[m_chest].z * 0.5f + shoulders.z * 0.5f};
    m_places.clear();
    const auto follow = [&](const Vec3& rest, const JointInfluences& influences) {
        float share = 0.0f;
        for (std::size_t slot = 0; slot < influences.m_joints.size(); ++slot) {
            share += m_follows[influences.m_joints[slot]] * influences.m_weights[slot];
        }
        if (share >= MOSTLY) {
            m_places.push_back({.m_rest = rest, .m_influences = influences});
        }
    };
    for (const WornCloth& garment : clothes) {
        for (std::size_t vertex = 0; vertex < garment.m_positions.size(); ++vertex) {
            follow(garment.m_positions[vertex], garment.m_influences[vertex]);
        }
    }
    for (std::size_t vertex = 0; vertex < covered.size(); ++vertex) {
        if (!covered[vertex]) {
            follow(body.m_surface.m_positions[vertex], m_space.surface().influences()[vertex]);
        }
    }
    keepOutermost();
}

void ShoulderMap::keepOutermost() {
    struct Found {
        std::size_t m_direction = 0;
        float m_reach = 0.0f;
        std::size_t m_place = 0;
    };
    std::vector<Found> found;
    found.reserve(m_places.size());
    for (std::size_t index = 0; index < m_places.size(); ++index) {
        const Vec3 away = m_places[index].m_rest - m_restCentre;
        const float reach = std::max(length(away), 1.0e-4f);
        const Corners corners = cornersOf(away * (1.0f / reach));
        const std::ptrdiff_t closest = std::ranges::max_element(corners.m_shares) - corners.m_shares.begin();
        found.push_back({corners.m_at[static_cast<std::size_t>(closest)], reach, index});
    }
    std::ranges::sort(found, [](const Found& a, const Found& b) {
        return a.m_direction != b.m_direction ? a.m_direction < b.m_direction : a.m_reach > b.m_reach;
    });
    std::vector<Place> kept;
    for (std::size_t index = 0; index < found.size(); ++index) {
        if (index < PLACES_PER_DIRECTION ||
            found[index - PLACES_PER_DIRECTION].m_direction != found[index].m_direction) {
            kept.push_back(m_places[found[index].m_place]);
        }
    }
    m_places = std::move(kept);
}

ShoulderMap::Corners ShoulderMap::cornersOf(const Vec3& way) {
    const float around = (std::atan2(way.x, way.z) / TURN + 1.0f) * static_cast<float>(AROUND);
    const float rise = std::clamp(
        (way.y - LOWEST_RISE) / (1.0f - LOWEST_RISE) * static_cast<float>(RISES - 1),
        0.0f,
        static_cast<float>(RISES - 1));
    const auto column = static_cast<std::size_t>(around);
    const std::size_t row = std::min(static_cast<std::size_t>(rise), RISES - 2);
    const float right = around - static_cast<float>(column);
    const float up = rise - static_cast<float>(row);
    const std::size_t from = column % AROUND;
    const std::size_t to = (column + 1) % AROUND;
    return {
        .m_at = {row * AROUND + from, row * AROUND + to, (row + 1) * AROUND + from, (row + 1) * AROUND + to},
        .m_shares = {(1.0f - right) * (1.0f - up), right * (1.0f - up), (1.0f - right) * up, right * up}};
}

void ShoulderMap::pose(std::span<const Transform> moved) {
    m_centre = transformPoint(moved[m_chest], m_restCentre);
    std::ranges::fill(m_reaches, 0.0f);
    std::ranges::fill(m_weights, 0.0f);
    for (const Place& place : m_places) {
        Vec3 posed{};
        for (std::size_t slot = 0; slot < place.m_influences.m_joints.size(); ++slot) {
            const auto weight = static_cast<float>(place.m_influences.m_weights[slot]);
            if (weight > 0.0f) {
                posed =
                    posed + transformPoint(moved[place.m_influences.m_joints[slot]], place.m_rest) * (weight / WHOLE);
            }
        }
        const Vec3 away = posed - m_centre;
        const float reach = std::max(length(away), 1.0e-4f);
        const Vec3 way = away * (1.0f / reach);
        if (way.y < LOWEST_RISE) {
            continue;
        }
        const Corners corners = cornersOf(way);
        const float outermost = std::exp((reach - TYPICAL_REACH) / LAYER);
        for (std::size_t corner = 0; corner < corners.m_at.size(); ++corner) {
            const float weight = corners.m_shares[corner] * outermost;
            m_reaches[corners.m_at[corner]] += weight * reach;
            m_weights[corners.m_at[corner]] += weight;
        }
    }
    for (std::size_t at = 0; at < m_reaches.size(); ++at) {
        const bool isKnown = m_weights[at] > NOTHING;
        m_grids[0].m_nearness[at] = isKnown ? m_weights[at] / m_reaches[at] : 0.0f;
        m_grids[0].m_known[at] = isKnown ? 1.0f : 0.0f;
    }
    fillGaps();
}

ShoulderMap::Grid::Grid(std::size_t around, std::size_t rises) :
        m_around(around), m_rises(rises), m_nearness(around * rises, 0.0f), m_known(around * rises, 0.0f) {
}

float ShoulderMap::Grid::between(float around, float rise) const {
    const float turned = around < 0.0f ? around + static_cast<float>(m_around) : around;
    const auto column = static_cast<std::size_t>(turned);
    const float up = std::clamp(rise, 0.0f, static_cast<float>(m_rises - 1));
    const std::size_t row = std::min(static_cast<std::size_t>(up), m_rises - 2);
    const float right = turned - static_cast<float>(column);
    const float above = up - static_cast<float>(row);
    const std::size_t from = column % m_around;
    const std::size_t to = (column + 1) % m_around;
    const auto along = [&](std::size_t of) {
        const std::size_t start = of * m_around;
        return m_nearness[start + from] * (1.0f - right) + m_nearness[start + to] * right;
    };
    return along(row) * (1.0f - above) + along(row + 1) * above;
}

void ShoulderMap::fillGaps() {
    for (std::size_t level = 1; level < m_grids.size(); ++level) {
        const Grid& fine = m_grids[level - 1];
        Grid& coarse = m_grids[level];
        std::ranges::fill(coarse.m_nearness, 0.0f);
        std::ranges::fill(coarse.m_known, 0.0f);
        for (std::size_t at = 0; at < fine.m_nearness.size(); ++at) {
            const std::size_t to = at / fine.m_around / 2 * coarse.m_around + at % fine.m_around / 2;
            coarse.m_nearness[to] += fine.m_nearness[at] * fine.m_known[at];
            coarse.m_known[to] += fine.m_known[at];
        }
        for (std::size_t at = 0; at < coarse.m_nearness.size(); ++at) {
            coarse.m_nearness[at] = coarse.m_known[at] > 0.0f ? coarse.m_nearness[at] / coarse.m_known[at] : 0.0f;
            coarse.m_known[at] = std::min(coarse.m_known[at], 1.0f);
        }
    }
    for (std::size_t level = m_grids.size() - 1; level-- > 0;) {
        Grid& fine = m_grids[level];
        for (std::size_t at = 0; at < fine.m_nearness.size(); ++at) {
            if (fine.m_known[at] == 0.0f) {
                const auto column = static_cast<float>(at % fine.m_around);
                const auto row = static_cast<float>(at / fine.m_around);
                fine.m_nearness[at] = m_grids[level + 1].between(column * 0.5f - 0.25f, row * 0.5f - 0.25f);
            }
        }
    }
    const Grid& whole = m_grids.front();
    for (std::size_t at = 0; at < m_reaches.size(); ++at) {
        const std::size_t row = at / AROUND;
        const std::size_t column = at % AROUND;
        const auto alongRow = [&](std::size_t of) {
            const std::size_t start = of * AROUND;
            return whole.m_nearness[start + (column + AROUND - 1) % AROUND] + 2.0f * whole.m_nearness[start + column] +
                   whole.m_nearness[start + (column + 1) % AROUND];
        };
        m_reaches[at] =
            16.0f / (alongRow(row > 0 ? row - 1 : row) + 2.0f * alongRow(row) + alongRow(std::min(row + 1, RISES - 1)));
    }
}

const Vec3& ShoulderMap::centre() const noexcept {
    return m_centre;
}

std::span<const float> ShoulderMap::reaches() const noexcept {
    return m_reaches;
}

float ShoulderMap::reach(const Vec3& way) const {
    const Corners corners = cornersOf(way);
    float reach = 0.0f;
    for (std::size_t corner = 0; corner < corners.m_at.size(); ++corner) {
        reach += m_reaches[corners.m_at[corner]] * corners.m_shares[corner];
    }
    return reach;
}

SurfaceDistance ShoulderMap::at(const Vec3& point) const {
    const Vec3 away = point - m_centre;
    const float distance = std::max(length(away), 1.0e-4f);
    const Vec3 way = away * (1.0f / distance);
    if (way.y < LOWEST_RISE) {
        return {.m_distance = FAR_AWAY, .m_outward = way};
    }
    const float outside = distance - reach(way);
    if (outside > NEAR) {
        return {.m_distance = outside, .m_outward = way};
    }
    const Vec3 aside = normalize(cross(std::abs(way.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}, way));
    const Vec3 upwards = cross(way, aside);
    const auto slope = [&](const Vec3& along) {
        return (reach(normalize(way + along * SLOPE_STEP)) - reach(normalize(way - along * SLOPE_STEP))) /
               (2.0f * SLOPE_STEP * distance);
    };
    const Vec3 steepest = way - aside * slope(aside) - upwards * slope(upwards);
    const float steepness = length(steepest);
    return {
        .m_distance = outside * smoothstep(-DEEPEST, -DEEP, outside) / steepness,
        .m_outward = steepest * (1.0f / steepness)};
}

}  // namespace MakersDozen::Creator
