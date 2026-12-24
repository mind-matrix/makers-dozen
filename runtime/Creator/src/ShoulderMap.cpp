#include "MakersDozen/Creator/ShoulderMap.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>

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
/// The most places followed. More would not show in the map.
constexpr std::size_t MOST_PLACES = 3000;
/// Where layers lie over each other, one this much further out, in metres, counts about three times as much.
constexpr float LAYER = 0.006f;
constexpr float TYPICAL_REACH = 0.25f;
/// Places are led out from up to `DEEP` metres inside, and less and less from further in, down to `DEEPEST`; the same
/// as in `HumanHair.slang`.
constexpr float DEEP = 0.07f;
constexpr float DEEPEST = 0.16f;
constexpr float NOTHING = 1.0e-12f;
constexpr int MOST_FILLING = 24;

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
    if (m_places.size() > MOST_PLACES) {
        const std::size_t all = m_places.size();
        for (std::size_t kept = 0; kept < MOST_PLACES; ++kept) {
            m_places[kept] = m_places[kept * all / MOST_PLACES];
        }
        m_places.resize(MOST_PLACES);
    }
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
        m_reaches[at] = m_weights[at] > NOTHING ? m_reaches[at] / m_weights[at] : 0.0f;
    }
    fillGaps();
}

void ShoulderMap::fillGaps() {
    for (int pass = 0; pass < MOST_FILLING; ++pass) {
        m_weights = m_reaches;
        bool whole = true;
        for (std::size_t at = 0; at < m_reaches.size(); ++at) {
            if (m_weights[at] > 0.0f) {
                continue;
            }
            const std::size_t row = at / AROUND;
            const std::size_t column = at % AROUND;
            float sum = 0.0f;
            int count = 0;
            for (const std::size_t near :
                 {row * AROUND + (column + 1) % AROUND,
                  row * AROUND + (column + AROUND - 1) % AROUND,
                  std::max(row, std::size_t{1}) * AROUND - AROUND + column,
                  std::min(row + 1, RISES - 1) * AROUND + column}) {
                sum += m_weights[near];
                count += m_weights[near] > 0.0f ? 1 : 0;
            }
            m_reaches[at] = count > 0 ? sum / static_cast<float>(count) : 0.0f;
            whole = whole && count > 0;
        }
        if (whole) {
            break;
        }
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
    return {.m_distance = outside * smoothstep(-DEEPEST, -DEEP, outside), .m_outward = way};
}

}  // namespace MakersDozen::Creator
