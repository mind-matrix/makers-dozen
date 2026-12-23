#include "MakersDozen/Creator/LimbGuard.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr int MOSTLY = 150;
constexpr float ARMPIT_BELOW_SHOULDER = 0.075f;
constexpr float TRUNK_BELOW_HIPS = 0.09f;
constexpr float HAND_HALF_WIDTH = 0.030f;
constexpr float EXTRA_ROOM = 0.004f;
constexpr std::array<std::string_view, 5> SPINE{"root", "spine04", "spine03", "spine02", "spine01"};
constexpr std::array<std::string_view, 2> SIDES{".L", ".R"};

/// Takes `point` from where the joint has moved it back to where it is at rest.
Vec3 toRest(const Transform& posed, const Vec3& rest, const Vec3& point) {
    return rest + rotate(conjugate(posed.rotation), point - posed.translation);
}

float meanReach(std::span<const float> reaches) {
    float sum = 0.0f;
    for (const float reach : reaches) {
        sum += reach;
    }
    return reaches.empty() ? 0.0f : sum / static_cast<float>(reaches.size());
}

}  // namespace

std::unique_ptr<LimbGuard> LimbGuard::create(const BodySpace& space) {
    std::unique_ptr<LimbGuard> guard(new LimbGuard());
    bool complete = true;
    const auto find = [&](const std::string& name) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        if (!joint.has_value()) {
            JUNK_LOG_ERROR(TAG, "createGuardFailed: reason=noJoint, joint=", std::string_view(name));
            complete = false;
        }
        return joint.value_or(0);
    };
    for (const std::string_view name : SPINE) {
        guard->m_spine.push_back(find(std::string(name)));
    }
    enum class Limb { NONE, TRUNK, LEFT_THIGH, RIGHT_THIGH, FOREARM };
    std::vector<Limb> limbs(space.jointCount(), Limb::NONE);
    for (const std::string_view name :
         {"root",
          "pelvis.L",
          "pelvis.R",
          "spine05",
          "spine04",
          "spine03",
          "spine02",
          "spine01",
          "clavicle.L",
          "clavicle.R"}) {
        limbs[find(std::string(name))] = Limb::TRUNK;
    }
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const std::string end(SIDES[side]);
        guard->m_thighs[side] = find("upperleg02" + end);
        guard->m_knees[side] = find("lowerleg01" + end);
        for (const std::string_view name : {"upperleg01", "upperleg02"}) {
            limbs[find(std::string(name) + end)] = side == 0 ? Limb::LEFT_THIGH : Limb::RIGHT_THIGH;
        }
    }
    guard->m_shoulder = find("upperarm01.L");
    guard->m_arm = {find("lowerarm01.L"), find("lowerarm02.L"), find("wrist.L")};
    limbs[guard->m_arm[0]] = Limb::FOREARM;
    limbs[guard->m_arm[1]] = Limb::FOREARM;
    if (!complete) {
        return nullptr;
    }
    const std::span<const JointInfluences> influences = space.surface().influences();
    for (std::uint32_t vertex = 0; vertex < influences.size(); ++vertex) {
        std::array<int, 5> shares{};
        for (std::size_t slot = 0; slot < 4; ++slot) {
            shares[static_cast<std::size_t>(limbs[influences[vertex].m_joints[slot]])] +=
                influences[vertex].m_weights[slot];
        }
        const auto belongs = [&](Limb limb) { return shares[static_cast<std::size_t>(limb)] >= MOSTLY; };
        if (belongs(Limb::TRUNK)) {
            guard->m_trunkVertices.push_back(vertex);
        } else if (belongs(Limb::LEFT_THIGH)) {
            guard->m_thighVertices[0].push_back(vertex);
        } else if (belongs(Limb::RIGHT_THIGH)) {
            guard->m_thighVertices[1].push_back(vertex);
        } else if (belongs(Limb::FOREARM)) {
            guard->m_forearmVertices.push_back(vertex);
        }
    }
    return guard;
}

void LimbGuard::measure(const BodyShape& body, float clothing) {
    m_rest = body.m_joints;
    m_clothing = clothing;
    const std::span<const Vec3> places = body.m_surface.m_positions;
    const float size = body.m_height / 1.7f;
    const Vec3 hips = m_rest[m_thighs[0]] * 0.5f + m_rest[m_thighs[1]] * 0.5f;
    const float middle = m_rest[m_spine[2]].z;
    m_parts[0] = measured(
        {0.0f, hips.y - TRUNK_BELOW_HIPS * size, middle},
        {0.0f, m_rest[m_shoulder].y - ARMPIT_BELOW_SHOULDER * size, middle},
        m_trunkVertices,
        places);
    for (std::size_t side = 0; side < 2; ++side) {
        m_parts[side + 1] = measured(m_rest[m_thighs[side]], m_rest[m_knees[side]], m_thighVertices[side], places);
    }
    const Vec3 elbow = m_rest[m_arm[0]];
    const Vec3 along = m_rest[m_arm[2]] - elbow;
    std::array<std::vector<float>, 3> thirds;
    for (const std::uint32_t vertex : m_forearmVertices) {
        const Vec3 from = places[vertex] - elbow;
        const float share = dot(from, along) / dot(along, along);
        if (from.x < -0.05f || share < 0.0f || share >= 1.0f) {
            continue;
        }
        thirds[static_cast<std::size_t>(share * 3.0f)].push_back(length(from - along * share));
    }
    m_girth = {
        .m_elbow = meanReach(thirds[0]),
        .m_forearm = meanReach(thirds[1]),
        .m_wrist = meanReach(thirds[2]),
        .m_hand = HAND_HALF_WIDTH * size};
}

LimbGuard::Girth LimbGuard::measured(
    const Vec3& from,
    const Vec3& to,
    std::span<const std::uint32_t> vertices,
    std::span<const Vec3> places) {
    Girth part{.m_from = from, .m_along = normalize(to - from), .m_length = length(to - from)};
    part.m_front = normalize(Vec3{0.0f, 0.0f, 1.0f} - part.m_along * part.m_along.z);
    part.m_right = cross(part.m_along, part.m_front);
    for (const std::uint32_t vertex : vertices) {
        const Vec3 away = places[vertex] - from;
        const float height = dot(away, part.m_along) / part.m_length;
        if (height < 0.0f || height >= 1.0f) {
            continue;
        }
        const float x = dot(away, part.m_right);
        const float z = dot(away, part.m_front);
        const float around = std::atan2(x, z) / TURN + 1.0f;
        const std::size_t spoke = static_cast<std::size_t>(around * static_cast<float>(SPOKES)) % SPOKES;
        float& reach = part.m_reach[static_cast<std::size_t>(height * static_cast<float>(RINGS))][spoke];
        reach = std::max(reach, std::hypot(x, z));
    }
    for (std::size_t pass = 0; pass < SPOKES; ++pass) {
        const auto before = part.m_reach;
        for (std::size_t ring = 0; ring < RINGS; ++ring) {
            for (std::size_t spoke = 0; spoke < SPOKES; ++spoke) {
                if (before[ring][spoke] > 0.0f) {
                    continue;
                }
                part.m_reach[ring][spoke] = std::max(
                    {before[ring][(spoke + 1) % SPOKES],
                     before[ring][(spoke + SPOKES - 1) % SPOKES],
                     before[ring == 0 ? 0 : ring - 1][spoke],
                     before[std::min(ring + 1, RINGS - 1)][spoke]});
            }
        }
    }
    return part;
}

LimbGuard::Exit LimbGuard::exitOf(const Girth& part, const Vec3& point, float radius) {
    const Vec3 away = point - part.m_from;
    const float height = dot(away, part.m_along) / part.m_length * static_cast<float>(RINGS) - 0.5f;
    const float x = dot(away, part.m_right);
    const float z = dot(away, part.m_front);
    const float distance = std::hypot(x, z);
    if (height < -1.0f || height > static_cast<float>(RINGS) || distance < 1.0e-4f) {
        return {};
    }
    const float spoke = (std::atan2(x, z) / TURN + 1.0f) * static_cast<float>(SPOKES) - 0.5f;
    const auto reachAt = [&](float at) {
        const float held = std::clamp(height, 0.0f, static_cast<float>(RINGS - 1));
        const auto ring = std::min(static_cast<std::size_t>(held), RINGS - 2);
        const auto first = static_cast<std::size_t>(at);
        const auto along = [&](std::size_t row) {
            return std::lerp(
                part.m_reach[row][first % SPOKES], part.m_reach[row][(first + 1) % SPOKES], at - std::floor(at));
        };
        return std::lerp(along(ring), along(ring + 1), held - static_cast<float>(ring));
    };
    const float reach = reachAt(spoke) + radius;
    if (reach <= distance) {
        return {};
    }
    const float slope =
        (reachAt(spoke + 1.0f) - reachAt(spoke - 1.0f)) / (2.0f * TURN / static_cast<float>(SPOKES)) / reach;
    const Vec3 outward = part.m_right * (x / distance) + part.m_front * (z / distance);
    const Vec3 around = part.m_right * (z / distance) - part.m_front * (x / distance);
    const Vec3 way = normalize(outward - around * slope);
    const float edge = std::clamp(std::min(height + 1.0f, static_cast<float>(RINGS) - height), 0.0f, 1.0f);
    return {.m_way = way, .m_depth = (reach - distance) * dot(way, outward) * edge};
}

const ArmGirth& LimbGuard::girth() const noexcept {
    return m_girth;
}

Vec3 LimbGuard::wayOut(std::span<const Transform> posed, const Vec3& point, float radius) const {
    const float room = radius + m_clothing + EXTRA_ROOM;
    const auto atRest = [&](std::size_t joint) { return toRest(posed[joint], m_rest[joint], point); };
    std::size_t lower = 0;
    const float height = atRest(m_spine[m_spine.size() / 2]).y;
    while (lower + 2 < m_spine.size() && height > m_rest[m_spine[lower + 1]].y) {
        ++lower;
    }
    const std::size_t below = m_spine[lower];
    const std::size_t above = m_spine[lower + 1];
    const float share =
        std::clamp((height - m_rest[below].y) / std::max(m_rest[above].y - m_rest[below].y, 1.0e-4f), 0.0f, 1.0f);
    const Exit trunk = exitOf(m_parts[0], atRest(below) * (1.0f - share) + atRest(above) * share, room);
    Vec3 way = rotate(posed[share < 0.5f ? below : above].rotation, trunk.m_way) * trunk.m_depth;
    float deepest = trunk.m_depth;
    for (std::size_t side = 0; side < m_thighs.size(); ++side) {
        const std::size_t thigh = m_thighs[side];
        const Exit exit = exitOf(m_parts[side + 1], atRest(thigh), room);
        if (exit.m_depth > deepest) {
            deepest = exit.m_depth;
            way = rotate(posed[thigh].rotation, exit.m_way) * exit.m_depth;
        }
    }
    return way;
}

}  // namespace MakersDozen::Creator
