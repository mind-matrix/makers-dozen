#include "MakersDozen/Creator/ClothMotion.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float STEP = 1.0f / 90.0f;
constexpr float LONGEST_CATCH_UP = 0.05f;
constexpr float JUMP = 0.5f;
constexpr float GRAVITY = 9.81f;
constexpr Vec3 DOWN{0.0f, -1.0f, 0.0f};
/// The share of its speed cloth loses every second to the air it moves, as a rate.
constexpr float DRAG = 3.2f;
/// How firmly every step draws cloth back to where the garment hangs, times how far it can swing.
constexpr float PULL = 0.0018f;
/// Half the density of air times the drag of a flat sheet, in kilograms a cubic metre.
constexpr float AIR = 0.6f;
/// The most the wind pushes, in metres a second squared.
constexpr float STRONGEST_PUSH = 45.0f;
/// How much of the wind's push comes and goes behind the character, and how long and fast the waves are.
constexpr float FLUTTER = 0.55f;
constexpr float FLUTTER_WAVE = 9.0f;
constexpr float FLUTTER_SPEED = 13.0f;
constexpr int PASSES = 4;
/// How much cloth resists being pushed together, against being pulled apart.
constexpr float CRUSH = 0.25f;
constexpr float RUB = 0.35f;
/// How little of a direction may lead away from a limb before the shortest way out is taken instead.
constexpr float LEAST_AWAY = 0.35f;
/// How much a limb must point towards cloth to push all of it aside.
constexpr float FULLY_TOWARDS = 0.25f;
/// How much more a limb must point towards cloth than at rest for the cloth to lie on it rather than as deep in it as
/// at rest.
constexpr float FULLY_RAISED = 0.45f;

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

Vec3 unit(const Vec3& vector, const Vec3& otherwise) {
    const float size = length(vector);
    return size > 1.0e-6f ? vector * (1.0f / size) : otherwise;
}

/// A gust at `place` and `time`, from -1 to 1: waves that run along with the wind.
float gust(const Vec3& place, float time) {
    const float along = place.y * FLUTTER_WAVE * 1.6f + place.z * FLUTTER_WAVE;
    return 0.5f * std::sin(along + time * FLUTTER_SPEED + place.x * 5.0f) +
           0.3f * std::sin(along * 0.57f + time * FLUTTER_SPEED * 1.71f - place.x * 11.0f) +
           0.2f * std::sin(place.x * 17.0f - time * FLUTTER_SPEED * 2.3f);
}

/// Where a point is around a limb.
struct Nearby {
    /// From the limb's middle line to the point.
    Vec3 m_across{};
    /// How thick the limb is there.
    float m_radius = 0.0f;
};

Nearby nearbyOf(const ClothLimb& limb, const Vec3& point) {
    const Vec3 along = limb.m_to - limb.m_from;
    const float size = dot(along, along);
    const float share = size > 0.0f ? std::clamp(dot(point - limb.m_from, along) / size, 0.0f, 1.0f) : 0.0f;
    return {
        .m_across = point - limb.m_from - along * share,
        .m_radius = limb.m_fromRadius + (limb.m_toRadius - limb.m_fromRadius) * share};
}

/// How much `limb` points in the direction `aside`, from -1 to 1.
float towards(const ClothLimb& limb, const Vec3& aside) {
    return dot(unit(limb.m_to - limb.m_from, {}), aside);
}

}  // namespace

float depthIn(const ClothLimb& limb, const Vec3& point) {
    const Nearby nearby = nearbyOf(limb, point);
    return std::max(nearby.m_radius - length(nearby.m_across), 0.0f);
}

Vec3 wayOut(const ClothLimb& limb, const Vec3& point, const Vec3& aside, float depth) {
    const Nearby nearby = nearbyOf(limb, point);
    const float radius = std::max(nearby.m_radius - depth, 0.0f);
    const float inside = radius * radius - dot(nearby.m_across, nearby.m_across);
    if (inside <= 0.0f) {
        return {};
    }
    const Vec3 along = unit(limb.m_to - limb.m_from, {});
    const Vec3 away = aside - along * dot(aside, along);
    const Vec3 direction = length(away) < LEAST_AWAY ? unit(nearby.m_across, aside) : unit(away, aside);
    const float far = dot(nearby.m_across, direction);
    const float share = std::clamp(towards(limb, aside) / FULLY_TOWARDS, 0.0f, 1.0f);
    return direction * ((std::sqrt(far * far + inside) - far) * share * limb.m_pushes);
}

std::unique_ptr<ClothNodes> ClothNodes::create(const ArrayFile& file, std::size_t surfaceSize) {
    if (!file.has("nodeVertices")) {
        return nullptr;
    }
    const auto vertices = file.array<std::uint16_t>("nodeVertices");
    const auto swing = file.array<float>("nodeSwing");
    const auto down = file.array<float>("nodeDown");
    const auto links = file.array<std::uint16_t>("nodeLinks");
    const auto stretch = file.array<float>("linkStretch");
    const auto triangles = file.array<std::uint16_t>("nodeTriangles");
    const auto isSleeve = file.array<std::uint8_t>("surfaceIsSleeve");
    const auto isNode = [&](std::uint16_t node) { return node < vertices.size(); };
    if (swing.size() != vertices.size() || down.size() != vertices.size() * 3 || links.size() != stretch.size() * 2 ||
        triangles.size() % 3 != 0 || isSleeve.size() != surfaceSize || !std::ranges::all_of(links, isNode) ||
        !std::ranges::all_of(triangles, isNode) ||
        !std::ranges::all_of(vertices, [&](std::uint16_t vertex) { return vertex < surfaceSize; })) {
        JUNK_LOG_ERROR(TAG, "createClothNodesFailed: reason=arraysDisagree");
        return nullptr;
    }
    auto nodes = std::make_unique<ClothNodes>();
    for (std::size_t node = 0; node < vertices.size(); ++node) {
        nodes->m_nodes.push_back(
            {.m_vertex = vertices[node],
             .m_swing = swing[node],
             .m_down = {down[node * 3], down[node * 3 + 1], down[node * 3 + 2]},
             .m_isSleeve = isSleeve[vertices[node]] != 0});
    }
    for (std::size_t link = 0; link < stretch.size(); ++link) {
        nodes->m_links.push_back({.m_nodes = {links[link * 2], links[link * 2 + 1]}, .m_stretch = stretch[link]});
    }
    for (std::size_t corner = 0; corner < triangles.size(); corner += 3) {
        nodes->m_triangles.push_back({triangles[corner], triangles[corner + 1], triangles[corner + 2]});
    }
    return nodes;
}

ClothMotion::ClothMotion(
    const ClothNodes& nodes,
    const SurfaceShape& shape,
    std::span<const JointInfluences> influences,
    std::vector<float> gaps,
    std::span<const ClothLimb> limbs,
    const ClothFeel& feel) :
        m_windPush(AIR / feel.m_weight), m_triangles(nodes.m_triangles), m_limbs(limbs.begin(), limbs.end()) {
    gaps.resize(nodes.m_nodes.size(), 0.0f);
    for (std::size_t node = 0; node < nodes.m_nodes.size(); ++node) {
        const ClothNodes::Node& baked = nodes.m_nodes[node];
        m_resting.push_back(
            {.m_place = shape.m_positions[baked.m_vertex],
             .m_outward = shape.m_normals[baked.m_vertex],
             .m_aside =
                 unit(shape.m_positions[baked.m_vertex] * Vec3{1.0f, 0.0f, 1.0f}, shape.m_normals[baked.m_vertex]),
             .m_down = baked.m_down,
             .m_influences = influences[baked.m_vertex],
             .m_swing = baked.m_swing * feel.m_limpness,
             .m_gap = std::max(gaps[node], 0.0f),
             .m_isSleeve = baked.m_isSleeve});
        for (const ClothLimb& limb : limbs) {
            m_lying.push_back(
                {.m_depth = depthIn(limb, m_resting.back().m_place),
                 .m_towards = towards(limb, m_resting.back().m_aside)});
        }
    }
    for (const ClothNodes::Link& link : nodes.m_links) {
        const Vec3 apart = m_resting[link.m_nodes[1]].m_place - m_resting[link.m_nodes[0]].m_place;
        m_links.push_back({.m_nodes = link.m_nodes, .m_length = length(apart) * link.m_stretch});
    }
}

std::vector<ClothMotion::Carried> ClothMotion::carry(std::span<const Transform> moved) const {
    std::vector<Carried> carried(m_resting.size());
    for (std::size_t node = 0; node < m_resting.size(); ++node) {
        const Resting& resting = m_resting[node];
        for (std::size_t slot = 0; slot < resting.m_influences.m_joints.size(); ++slot) {
            const float weight = static_cast<float>(resting.m_influences.m_weights[slot]) / 255.0f;
            if (weight <= 0.0f) {
                continue;
            }
            const Transform& joint = moved[resting.m_influences.m_joints[slot]];
            carried[node].m_place = carried[node].m_place + transformPoint(joint, resting.m_place) * weight;
            carried[node].m_outward = carried[node].m_outward + rotate(joint.rotation, resting.m_outward) * weight;
            carried[node].m_aside = carried[node].m_aside + rotate(joint.rotation, resting.m_aside) * weight;
            carried[node].m_down = carried[node].m_down + rotate(joint.rotation, resting.m_down) * weight;
        }
        carried[node].m_outward = unit(carried[node].m_outward, {0.0f, 0.0f, 1.0f});
        carried[node].m_aside = unit(carried[node].m_aside, carried[node].m_outward);
        carried[node].m_down = unit(carried[node].m_down, DOWN);
    }
    return carried;
}

void ClothMotion::shade(std::span<const Vec3> places, std::vector<Vec3>& normals) const {
    normals.assign(places.size(), Vec3{});
    for (const std::array<std::uint16_t, 3>& triangle : m_triangles) {
        const Vec3 facing = cross(places[triangle[1]] - places[triangle[0]], places[triangle[2]] - places[triangle[0]]);
        for (const std::uint16_t node : triangle) {
            normals[node] = normals[node] + facing;
        }
    }
    for (std::size_t node = 0; node < normals.size(); ++node) {
        normals[node] = unit(normals[node], m_carried[node].m_outward);
    }
}

void ClothMotion::advance(
    float seconds,
    std::span<const Transform> moved,
    const Air& air,
    std::span<const ClothLimb> limbs) {
    if (m_resting.empty()) {
        return;
    }
    const std::vector<Carried> goals = carry(moved);
    if (m_carried.empty() || length(goals[0].m_place - m_carried[0].m_place) > JUMP) {
        m_carried = goals;
        m_limbs.assign(limbs.begin(), limbs.end());
        m_places.resize(goals.size());
        std::ranges::transform(goals, m_places.begin(), &Carried::m_place);
        m_before = m_places;
        m_owed = 0.0f;
    }
    shade(m_places, m_normals);
    m_owed = std::min(m_owed + seconds, LONGEST_CATCH_UP);
    const int steps = static_cast<int>(m_owed / STEP);
    for (int left = steps; left > 0; --left) {
        step(1.0f / static_cast<float>(left), goals, air, limbs);
        m_owed -= STEP;
    }
    std::vector<Vec3> carriedPlaces(m_carried.size());
    std::ranges::transform(m_carried, carriedPlaces.begin(), &Carried::m_place);
    shade(m_places, m_normals);
    shade(carriedPlaces, m_carriedNormals);
}

void ClothMotion::step(
    float share,
    const std::vector<Carried>& goals,
    const Air& air,
    std::span<const ClothLimb> limbs) {
    for (std::size_t limb = 0; limb < std::min(limbs.size(), m_limbs.size()); ++limb) {
        m_limbs[limb].m_from = mix(m_limbs[limb].m_from, limbs[limb].m_from, share);
        m_limbs[limb].m_to = mix(m_limbs[limb].m_to, limbs[limb].m_to, share);
        m_limbs[limb].m_pushes = limbs[limb].m_pushes;
    }
    m_clock += STEP;
    const float keep = std::exp(-DRAG * STEP);
    for (std::size_t node = 0; node < m_places.size(); ++node) {
        Carried& carried = m_carried[node];
        carried.m_place = mix(carried.m_place, goals[node].m_place, share);
        carried.m_outward = unit(mix(carried.m_outward, goals[node].m_outward, share), goals[node].m_outward);
        carried.m_aside = unit(mix(carried.m_aside, goals[node].m_aside, share), goals[node].m_aside);
        carried.m_down = mix(carried.m_down, goals[node].m_down, share);
        const Vec3 moved = m_places[node] - m_before[node];
        m_before[node] = m_places[node];
        if (m_resting[node].m_swing <= 0.0f) {
            m_places[node] = carried.m_place;
            continue;
        }
        const Vec3 past = air.m_wind - moved * (1.0f / STEP);
        const float facing = dot(past, m_normals[node]);
        const float waves =
            facing > 0.0f ? FLUTTER * gust(carried.m_place, m_clock) * dot(air.m_wind, air.m_wind) : 0.0f;
        const float push =
            std::clamp(m_windPush * (facing * std::abs(facing) + waves), -STRONGEST_PUSH, STRONGEST_PUSH);
        const Vec3 pushed = m_normals[node] * push + (DOWN - carried.m_down) * GRAVITY + air.m_push;
        m_places[node] = m_places[node] + moved * keep + pushed * (STEP * STEP);
        m_places[node] = mix(m_places[node], carried.m_place, std::min(PULL / m_resting[node].m_swing, 1.0f));
    }
    for (int pass = 0; pass < PASSES; ++pass) {
        for (const Link& link : m_links) {
            const auto [first, second] = link.m_nodes;
            const bool frees = m_resting[first].m_swing > 0.0f;
            const bool givesWay = m_resting[second].m_swing > 0.0f;
            const Vec3 apart = m_places[second] - m_places[first];
            const float now = length(apart);
            if (now < 1.0e-6f || (!frees && !givesWay)) {
                continue;
            }
            const float firm = (now > link.m_length ? 1.0f : CRUSH) * (frees && givesWay ? 0.5f : 1.0f);
            const Vec3 change = apart * (firm * (now - link.m_length) / now);
            if (frees) {
                m_places[first] = m_places[first] + change;
            }
            if (givesWay) {
                m_places[second] = m_places[second] - change;
            }
        }
        for (std::size_t node = 0; node < m_places.size(); ++node) {
            hold(node, m_carried[node]);
        }
    }
}

void ClothMotion::hold(std::size_t node, const Carried& carried) {
    const Resting& resting = m_resting[node];
    Vec3 swung = m_places[node] - carried.m_place;
    const float far = length(swung);
    if (far > resting.m_swing) {
        swung = far > 0.0f ? swung * (resting.m_swing / far) : swung;
    }
    const float inside = -resting.m_gap - dot(swung, carried.m_outward);
    if (inside > 0.0f) {
        swung = swung + carried.m_outward * inside;
        m_before[node] = mix(m_before[node], carried.m_place + swung, RUB);
    }
    m_places[node] = carried.m_place + swung;
    if (resting.m_isSleeve) {
        return;
    }
    for (std::size_t limb = 0; limb < m_limbs.size(); ++limb) {
        const Lying& lying = m_lying[node * m_limbs.size() + limb];
        const float raised = (towards(m_limbs[limb], carried.m_aside) - lying.m_towards) / FULLY_RAISED;
        const float depth = lying.m_depth * (1.0f - std::clamp(raised, 0.0f, 1.0f));
        m_places[node] = m_places[node] + wayOut(m_limbs[limb], m_places[node], carried.m_aside, depth);
    }
}

void ClothMotion::settle() {
    m_carried.clear();
}

Vec3 ClothMotion::swung(std::size_t node) const {
    return m_places[node] - m_carried[node].m_place;
}

Vec3 ClothMotion::leant(std::size_t node) const {
    return m_normals[node] - m_carriedNormals[node];
}

std::size_t ClothMotion::size() const noexcept {
    return m_resting.size();
}

}  // namespace MakersDozen::Creator
