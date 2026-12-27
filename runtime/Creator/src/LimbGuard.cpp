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
/// How much of a vertex, in 255ths, a limb or finger has to move to be measured with it.
constexpr int MOSTLY = 150;
constexpr float ARMPIT_BELOW_SHOULDER = 0.075f;
constexpr float TRUNK_BELOW_HIPS = 0.09f;
constexpr float HAND_HALF_WIDTH = 0.030f;
constexpr float EXTRA_ROOM = 0.003f;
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
    std::vector<Limb> limbs(space.flesh().first(), Limb::NONE);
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
    for (std::size_t finger = 0; finger < FINGERS; ++finger) {
        guard->m_lastJoints[finger] = find("finger" + std::to_string(finger + 1) + "-3.L");
    }
    if (!complete) {
        return nullptr;
    }
    guard->m_limbShares.resize(space.jointCount());
    for (std::size_t joint = 0; joint < space.jointCount(); ++joint) {
        for (std::size_t bone = 0; bone < limbs.size(); ++bone) {
            guard->m_limbShares[joint][static_cast<std::size_t>(limbs[bone])] += space.flesh().shareOf(joint, bone);
        }
    }
    const std::span<const JointInfluences> influences = space.surface().influences();
    for (std::uint32_t vertex = 0; vertex < influences.size(); ++vertex) {
        if (const auto [limb, share] = guard->limbOf(influences[vertex]); share >= MOSTLY) {
            guard->m_vertices[static_cast<std::size_t>(limb)].push_back(vertex);
        }
        for (std::size_t slot = 0; slot < influences[vertex].m_joints.size(); ++slot) {
            const auto finger = std::ranges::find(guard->m_lastJoints, influences[vertex].m_joints[slot]);
            if (finger != guard->m_lastJoints.end() && influences[vertex].m_weights[slot] >= MOSTLY) {
                guard->m_fingerVertices[static_cast<std::size_t>(finger - guard->m_lastJoints.begin())].push_back(
                    vertex);
            }
        }
    }
    return guard;
}

std::pair<LimbGuard::Limb, int> LimbGuard::limbOf(const JointInfluences& influences) const {
    std::array<float, static_cast<std::size_t>(Limb::COUNT)> shares{};
    for (std::size_t slot = 0; slot < influences.m_joints.size(); ++slot) {
        for (std::size_t limb = 0; limb < shares.size(); ++limb) {
            shares[limb] += m_limbShares[influences.m_joints[slot]][limb] * influences.m_weights[slot];
        }
    }
    const auto most = std::ranges::max_element(shares);
    return {static_cast<Limb>(most - shares.begin()), static_cast<int>(std::lround(*most))};
}

void LimbGuard::measure(const BodyShape& body, std::span<const WornCloth> clothes) {
    m_rest = body.m_joints;
    Limbs skin;
    for (std::size_t limb = 0; limb < skin.size(); ++limb) {
        for (const std::uint32_t vertex : m_vertices[limb]) {
            skin[limb].push_back(body.m_surface.m_positions[vertex]);
        }
    }
    const auto of = [](const Limbs& limbs, Limb limb) -> const Places& {
        return limbs[static_cast<std::size_t>(limb)];
    };
    const float size = body.m_height / 1.7f;
    const Vec3 hips = m_rest[m_thighs[0]] * 0.5f + m_rest[m_thighs[1]] * 0.5f;
    const float middle = m_rest[m_spine[2]].z;
    float lowest = hips.y - TRUNK_BELOW_HIPS * size;
    std::vector<Limbs> worn(clothes.size());
    for (std::size_t garment = 0; garment < clothes.size(); ++garment) {
        for (std::size_t vertex = 0; vertex < clothes[garment].m_positions.size(); ++vertex) {
            const Limb limb = limbOf(clothes[garment].m_influences[vertex]).first;
            worn[garment][static_cast<std::size_t>(limb)].push_back(clothes[garment].m_positions[vertex]);
        }
        for (const Vec3& place : of(worn[garment], Limb::TRUNK)) {
            lowest = std::min(lowest, place.y);
        }
    }
    m_parts[0] = measured(
        {0.0f, lowest, middle},
        {0.0f, m_rest[m_shoulder].y - ARMPIT_BELOW_SHOULDER * size, middle},
        of(skin, Limb::TRUNK));
    m_parts[1] = measured(m_rest[m_thighs[0]], m_rest[m_knees[0]], of(skin, Limb::LEFT_THIGH));
    m_parts[2] = measured(m_rest[m_thighs[1]], m_rest[m_knees[1]], of(skin, Limb::RIGHT_THIGH));
    std::array<float, 3> arm = forearmReach(of(skin, Limb::FOREARM));
    for (std::size_t garment = 0; garment < clothes.size(); ++garment) {
        const float firmness = clothes[garment].m_firmness;
        cover(m_parts[0], of(worn[garment], Limb::TRUNK), firmness);
        cover(m_parts[1], of(worn[garment], Limb::LEFT_THIGH), firmness);
        cover(m_parts[2], of(worn[garment], Limb::RIGHT_THIGH), firmness);
        const std::array<float, 3> sleeve = forearmReach(of(worn[garment], Limb::FOREARM));
        std::ranges::transform(arm, sleeve, arm.begin(), [](float a, float b) { return std::max(a, b); });
    }
    for (Girth& part : m_parts) {
        part.m_dressed = part.m_reach;
    }
    m_girth = {.m_elbow = arm[0], .m_forearm = arm[1], .m_wrist = arm[2], .m_hand = HAND_HALF_WIDTH * size};
    measureFingers(body.m_surface.m_positions);
}

void LimbGuard::add(const WornCloth& hanging) {
    Limbs limbs;
    for (std::size_t vertex = 0; vertex < hanging.m_positions.size(); ++vertex) {
        const Limb limb = limbOf(hanging.m_influences[vertex]).first;
        limbs[static_cast<std::size_t>(limb)].push_back(hanging.m_positions[vertex]);
    }
    cover(m_parts[0], limbs[static_cast<std::size_t>(Limb::TRUNK)], hanging.m_firmness);
    cover(m_parts[1], limbs[static_cast<std::size_t>(Limb::LEFT_THIGH)], hanging.m_firmness);
    cover(m_parts[2], limbs[static_cast<std::size_t>(Limb::RIGHT_THIGH)], hanging.m_firmness);
}

std::array<float, 3> LimbGuard::forearmReach(std::span<const Vec3> places) const {
    const Vec3 elbow = m_rest[m_arm[0]];
    const Vec3 along = m_rest[m_arm[2]] - elbow;
    std::array<std::vector<float>, 3> thirds;
    for (const Vec3& place : places) {
        const Vec3 from = place - elbow;
        const float share = dot(from, along) / dot(along, along);
        if (place.x > 0.0f && share >= 0.0f && share < 1.0f) {
            thirds[static_cast<std::size_t>(share * 3.0f)].push_back(length(from - along * share));
        }
    }
    return {meanReach(thirds[0]), meanReach(thirds[1]), meanReach(thirds[2])};
}

void LimbGuard::measureFingers(std::span<const Vec3> skin) {
    for (std::size_t finger = 0; finger < FINGERS; ++finger) {
        const Vec3 joint = m_rest[m_lastJoints[finger]];
        Vec3 end{};
        for (const std::uint32_t vertex : m_fingerVertices[finger]) {
            const Vec3 from = skin[vertex] - joint;
            end = dot(from, from) > dot(end, end) ? from : end;
        }
        const Vec3 along = dot(end, end) > 0.0f ? normalize(end) : Vec3{0.0f, -1.0f, 0.0f};
        std::vector<float> reaches;
        for (const std::uint32_t vertex : m_fingerVertices[finger]) {
            const Vec3 from = skin[vertex] - joint;
            reaches.push_back(length(from - along * dot(from, along)));
        }
        const float radius = meanReach(reaches);
        m_fingerEnds[finger] = {.m_tip = end - along * std::min(radius, length(end)), .m_radius = radius};
    }
}

LimbGuard::Reaches LimbGuard::reachesOf(const Girth& part, std::span<const Vec3> places) {
    Reaches reaches{};
    for (const Vec3& place : places) {
        const Vec3 away = place - part.m_from;
        const float height = dot(away, part.m_along) / part.m_length;
        if (height < 0.0f || height >= 1.0f) {
            continue;
        }
        const float x = dot(away, part.m_right);
        const float z = dot(away, part.m_front);
        const float around = std::atan2(x, z) / TURN + 1.0f;
        const std::size_t spoke = static_cast<std::size_t>(around * static_cast<float>(SPOKES)) % SPOKES;
        float& reach = reaches[static_cast<std::size_t>(height * static_cast<float>(RINGS))][spoke];
        reach = std::max(reach, std::hypot(x, z));
    }
    return reaches;
}

float LimbGuard::furthestOf(const Reaches& reaches) {
    float furthest = 0.0f;
    for (const std::array<float, SPOKES>& ring : reaches) {
        furthest = std::max(furthest, *std::ranges::max_element(ring));
    }
    return furthest;
}

LimbGuard::Girth LimbGuard::measured(const Vec3& from, const Vec3& to, std::span<const Vec3> skin) {
    Girth part{.m_from = from, .m_along = normalize(to - from), .m_length = length(to - from)};
    part.m_front = normalize(Vec3{0.0f, 0.0f, 1.0f} - part.m_along * part.m_along.z);
    part.m_right = cross(part.m_along, part.m_front);
    part.m_reach = reachesOf(part, skin);
    for (std::size_t pass = 0; pass < SPOKES; ++pass) {
        const Reaches before = part.m_reach;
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
    part.m_leantOn = part.m_reach;
    part.m_furthest = furthestOf(part.m_reach);
    return part;
}

void LimbGuard::cover(Girth& part, std::span<const Vec3> cloth, float firmness) {
    const Reaches over = reachesOf(part, cloth);
    for (std::size_t ring = 0; ring < RINGS; ++ring) {
        for (std::size_t spoke = 0; spoke < SPOKES; ++spoke) {
            float& pressed = part.m_leantOn[ring][spoke];
            pressed += std::max(over[ring][spoke] - pressed, 0.0f) * firmness;
            part.m_reach[ring][spoke] = std::max(part.m_reach[ring][spoke], over[ring][spoke]);
        }
    }
    part.m_furthest = furthestOf(part.m_reach);
}

LimbGuard::Exit LimbGuard::exitOf(const Girth& part, const Reaches& reaches, const Vec3& point, float radius) {
    const Vec3 away = point - part.m_from;
    const float height = dot(away, part.m_along) / part.m_length * static_cast<float>(RINGS) - 0.5f;
    const float x = dot(away, part.m_right);
    const float z = dot(away, part.m_front);
    const float distance = std::hypot(x, z);
    if (height < -1.0f || height > static_cast<float>(RINGS) || distance < 1.0e-4f ||
        distance > part.m_furthest + radius) {
        return {};
    }
    const float spoke = (std::atan2(x, z) / TURN + 1.0f) * static_cast<float>(SPOKES) - 0.5f;
    const auto reachAt = [&](float at) {
        const float held = std::clamp(height, 0.0f, static_cast<float>(RINGS - 1));
        const auto ring = std::min(static_cast<std::size_t>(held), RINGS - 2);
        const auto first = static_cast<std::size_t>(at);
        const auto along = [&](std::size_t row) {
            return std::lerp(reaches[row][first % SPOKES], reaches[row][(first + 1) % SPOKES], at - std::floor(at));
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

const std::array<FingerEnd, LimbGuard::FINGERS>& LimbGuard::fingerEnds() const noexcept {
    return m_fingerEnds;
}

Vec3 LimbGuard::wayOut(std::span<const Transform> posed, const GuardedBall& ball) const {
    const float room = ball.m_radius + EXTRA_ROOM;
    const auto atRest = [&](std::size_t joint) { return toRest(posed[joint], m_rest[joint], ball.m_centre); };
    const auto exit = [&](const Girth& part, const Vec3& point) {
        const Reaches& outermost = ball.m_ignoresHanging ? part.m_dressed : part.m_reach;
        return exitOf(part, ball.m_leansOnCloth ? part.m_leantOn : outermost, point, room);
    };
    std::size_t lower = 0;
    const float height = atRest(m_spine[m_spine.size() / 2]).y;
    while (lower + 2 < m_spine.size() && height > m_rest[m_spine[lower + 1]].y) {
        ++lower;
    }
    const std::size_t below = m_spine[lower];
    const std::size_t above = m_spine[lower + 1];
    const float share =
        std::clamp((height - m_rest[below].y) / std::max(m_rest[above].y - m_rest[below].y, 1.0e-4f), 0.0f, 1.0f);
    const Exit trunk = exit(m_parts[0], atRest(below) * (1.0f - share) + atRest(above) * share);
    Vec3 way = rotate(posed[share < 0.5f ? below : above].rotation, trunk.m_way) * trunk.m_depth;
    float deepest = trunk.m_depth;
    for (std::size_t side = 0; side < m_thighs.size(); ++side) {
        const std::size_t thigh = m_thighs[side];
        const Exit out = exit(m_parts[side + 1], atRest(thigh));
        if (out.m_depth > deepest) {
            deepest = out.m_depth;
            way = rotate(posed[thigh].rotation, out.m_way) * out.m_depth;
        }
    }
    return way;
}

}  // namespace MakersDozen::Creator
