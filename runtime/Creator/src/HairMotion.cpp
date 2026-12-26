#include "MakersDozen/Creator/HairMotion.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "Junk/Core/Quat.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr float STEP = 1.0f / 90.0f;
constexpr float LONGEST_CATCH_UP = 0.1f;
constexpr float GRAVITY = 9.81f;
/// How much of its speed through the air hair loses on every metre of it, so that a breeze hardly moves hair and a
/// strong wind makes it stream.
constexpr float DRAG = 0.5f;
/// The share of its speed past the head that hair loses every second, as a rate, and the share it loses where it hits
/// the body.
constexpr float RUBBING = 12.0f;
constexpr float CAUGHT = 0.7f;
/// How hard still air plays with hair, in metres per second squared, and how much harder for every square of the wind's
/// speed.
constexpr float AIR = 0.2f;
constexpr float GUSTS = 0.05f;
/// The share of the pull on a node to keep its distance that is taken from the speed of the node that holds it. Without
/// it, hair would gain speed from keeping its length.
constexpr float TAKEN_BACK = 0.9f;
constexpr float JUMP = 0.5f;
/// How firmly a node is held from which on it turns with the head in every direction.
constexpr float TURNS_WITH_HEAD = 0.15f;
/// Over which length hair that hangs comes to stay with the body when the head turns, in metres.
constexpr float TWISTS_OVER = 0.12f;
/// How firmly hair keeps the way it is combed from node to node where it hangs down far.
constexpr float LIMP = 0.012f;
/// How firmly hair that hangs down far is drawn to where its style has it.
constexpr float DRAWN_BACK = 0.003f;
/// Into how many pieces the curve between two nodes is divided.
constexpr std::size_t PIECES = 3;
constexpr int PASSES = 3;
/// How far off a surface a guide lies on it no longer, in metres, how high hair may stand that lies on nothing, and how
/// much higher from node to node: down from where it lies, and up towards the head.
constexpr float LIES_WITHIN = 0.03f;
constexpr float STANDS_FREE = 0.6f;
constexpr float SPREADS_DOWN = 0.006f;
constexpr float SPREADS_UP = 0.035f;

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

/// What is left of `turn` when it no longer tilts: the turn about the vertical.
Quat upright(const Quat& turn) {
    const float size = std::sqrt(turn.y * turn.y + turn.w * turn.w);
    return size > 1.0e-3f ? Quat{0.0f, turn.y / size, 0.0f, turn.w / size} : Quat::identity();
}

/// A turn `share` of the way from `from` to `to`, which are not far apart.
Quat between(const Quat& from, const Quat& to, float share) {
    const float side = from.x * to.x + from.y * to.y + from.z * to.z + from.w * to.w < 0.0f ? -share : share;
    const float rest = 1.0f - share;
    return normalize(Quat{
        from.x * rest + to.x * side,
        from.y * rest + to.y * side,
        from.z * rest + to.z * side,
        from.w * rest + to.w * side});
}

Transform partOfTheWay(const Transform& from, const Transform& to, float share) {
    return {
        .translation = mix(from.translation, to.translation, share),
        .rotation = between(from.rotation, to.rotation, share)};
}

Vec3 takenBack(const Transform& moved, const Vec3& point) {
    return rotate(conjugate(moved.rotation), point - moved.translation);
}

}  // namespace

HairMotion::HairMotion(
    std::vector<Vec3> points,
    std::vector<float> holds,
    std::vector<float> gaps,
    std::size_t nodes,
    float stiffness) :
        m_rest(std::move(points)),
        m_holds(std::move(holds)),
        m_gaps(std::move(gaps)),
        m_places(m_rest),
        m_before(m_rest),
        m_nodes(nodes),
        m_stiffness(stiffness) {
    m_holds.resize(m_rest.size(), 0.0f);
    m_gaps.resize(m_rest.size(), 0.0f);
    const float free = 1.0f - stiffness * stiffness;
    m_hangs.reserve(m_rest.size());
    std::ranges::transform(m_holds, std::back_inserter(m_hangs), [&](float hold) {
        return free * (1.0f - std::min(hold / TURNS_WITH_HEAD, 1.0f));
    });
    m_lies.resize(m_rest.size(), 0.0f);
    for (std::size_t at = 0; at < m_rest.size(); ++at) {
        if (at % m_nodes != 0) {
            const float hung = length(m_rest[at] - m_rest[at - 1]) * m_hangs[at];
            m_lies[at] = std::min(m_lies[at - 1] + hung / TWISTS_OVER, 1.0f);
        }
    }
    m_styled = m_rest;
}

Quat HairMotion::hanging(std::size_t index, const Quat& above) const {
    return between(above, between(upright(m_head.rotation), m_body, m_lies[index]), m_hangs[index]);
}

void HairMotion::style() {
    for (std::size_t index = 0; index < m_rest.size(); ++index) {
        m_styled[index] =
            index % m_nodes == 0
                ? transformPoint(m_head, m_rest[index])
                : m_styled[index - 1] + rotate(hanging(index, m_head.rotation), m_rest[index] - m_rest[index - 1]);
    }
}

void HairMotion::carry(const Vec3& by) {
    for (Vec3& point : m_rest) {
        point = point + by;
    }
    settle(m_head, m_body);
}

void HairMotion::settle(const Transform& head, const Quat& body) {
    m_head = head;
    m_body = upright(body);
    if (m_nodes > 0) {
        style();
    }
    m_places = m_styled;
    m_before = m_places;
    m_owed = 0.0f;
}

bool HairMotion::advance(
    float seconds,
    const Transform& head,
    const Air& air,
    std::span<const HairObstacle> obstacles,
    const Quat& body) {
    if (m_nodes == 0) {
        return false;
    }
    if (length(head.translation - m_head.translation) > JUMP) {
        settle(head, body);
        return true;
    }
    m_owed = std::min(m_owed + seconds, LONGEST_CATCH_UP);
    const int steps = static_cast<int>(m_owed / STEP);
    const Transform from = m_head;
    const Quat bodyFrom = m_body;
    for (int index = 1; index <= steps; ++index) {
        const float share = static_cast<float>(index) / static_cast<float>(steps);
        m_head = partOfTheWay(from, head, share);
        m_body = between(bodyFrom, upright(body), share);
        step(STEP, air, obstacles, share);
    }
    if (steps > 0) {
        m_owed -= STEP * static_cast<float>(steps);
    }
    return steps > 0;
}

void HairMotion::step(float seconds, const Air& air, std::span<const HairObstacle> obstacles, float share) {
    m_clock += seconds;
    m_obstacles.assign(obstacles.begin(), obstacles.end());
    for (HairObstacle& obstacle : m_obstacles) {
        obstacle.m_moved = partOfTheWay(obstacle.m_movedBefore, obstacle.m_moved, share);
    }
    m_styledBefore = m_styled;
    style();
    const float pastHead = 1.0f - std::exp(-RUBBING * seconds);
    const Vec3 fall = (Vec3{0.0f, -GRAVITY, 0.0f} + air.m_push) * (seconds * seconds);
    const float firm = m_stiffness * m_stiffness;
    const float gusts = AIR + GUSTS * dot(air.m_wind, air.m_wind);
    for (std::size_t start = 0; start < m_rest.size(); start += m_nodes) {
        const float phase = static_cast<float>(start) * 0.37f;
        const Vec3 stirred = Vec3{std::sin(m_clock * 1.3f + phase), 0.0f, std::cos(m_clock * 0.9f + phase * 1.7f)} *
                             (gusts * seconds * seconds);
        m_before[start] = m_places[start];
        m_places[start] = transformPoint(m_head, m_rest[start]);
        Quat turn = m_head.rotation;
        for (std::size_t at = start + 1; at < start + m_nodes; ++at) {
            const float down = static_cast<float>(at - start) / static_cast<float>(m_nodes - 1);
            const Vec3 styled = m_styled[at];
            const Vec3 carried = styled - m_styledBefore[at];
            const Vec3 moved = m_places[at] - m_before[at];
            const Vec3 blown = air.m_wind * seconds;
            const float throughAir = 1.0f - std::exp(-DRAG * length(blown - moved));
            const Vec3 speed = mix(mix(moved, carried, pastHead), blown, throughAir * (1.0f - firm));
            m_before[at] = m_places[at];
            m_places[at] = m_places[at] + speed + (fall + stirred) * (1.0f - firm);
            const float kept = (0.02f + 0.55f * firm) * (1.0f - down) + 0.22f * firm + 0.0035f;
            const float whole = std::max(kept + (std::min(DRAWN_BACK, kept) - kept) * m_lies[at], m_holds[at]);
            const Vec3 shaped = m_places[at - 1] + rotate(hanging(at, turn), m_rest[at] - m_rest[at - 1]);
            const float combed = 0.05f + 0.55f * m_stiffness * (1.0f - 0.5f * down);
            const float local = combed + (std::min(LIMP, combed) - combed) * m_lies[at];
            m_places[at] = mix(mix(m_places[at], shaped, local), styled, whole);
            turn = normalize(
                turnBetween(rotate(turn, m_rest[at] - m_rest[at - 1]), m_places[at] - m_places[at - 1]) * turn);
        }
        for (int pass = 0; pass < PASSES; ++pass) {
            for (std::size_t at = start + 1; at < start + m_nodes; ++at) {
                for (const HairObstacle& obstacle :
                     std::span(m_obstacles).first(pass + 1 == PASSES ? m_obstacles.size() : 0)) {
                    const Vec3 local = takenBack(obstacle.m_moved, m_places[at]);
                    if (local.y > obstacle.m_highest || std::abs(local.x) > obstacle.m_widest) {
                        continue;
                    }
                    const float gap = std::max(m_gaps[at], obstacle.m_padding);
                    const SurfaceDistance near = obstacle.m_skin->at(local);
                    if (near.m_distance < gap) {
                        const Vec3 push = rotate(obstacle.m_moved.rotation, near.m_outward) * (gap - near.m_distance);
                        m_places[at] = m_places[at] + push;
                        m_before[at] = mix(m_before[at] + push, m_places[at], CAUGHT);
                    }
                }
                const Vec3 apart = m_places[at] - m_places[at - 1];
                const float now = length(apart);
                const float wanted = length(m_rest[at] - m_rest[at - 1]);
                if (now > 1.0e-6f) {
                    const Vec3 pulled = apart * (wanted / now - 1.0f);
                    m_places[at] = m_places[at] + pulled;
                    if (at > start + 1) {
                        m_before[at - 1] = m_before[at - 1] + pulled * TAKEN_BACK;
                    }
                }
            }
        }
    }
}

std::vector<float> HairMotion::heightsOver(const SkinDistanceInterface& skin, float padding) const {
    std::vector<float> heights(m_places.size());
    std::vector<float> loose(m_nodes);
    for (std::size_t start = 0; start < m_places.size(); start += m_nodes) {
        for (std::size_t at = 0; at < m_nodes; ++at) {
            const float height = skin.at(m_places[start + at]).m_distance;
            heights[start + at] = std::max(height, padding);
            loose[at] = at > 0 ? STANDS_FREE * std::clamp((height - padding) / LIES_WITHIN, 0.0f, 1.0f) : STANDS_FREE;
        }
        for (std::size_t at = 1; at < m_nodes; ++at) {
            loose[at] = std::min(loose[at], loose[at - 1] + SPREADS_DOWN);
        }
        for (std::size_t at = m_nodes - 1; at > 0; --at) {
            loose[at - 1] = std::min(loose[at - 1], loose[at] + SPREADS_UP);
        }
        for (std::size_t at = 0; at < m_nodes; ++at) {
            heights[start + at] = std::min(heights[start + at] + loose[at], STANDS_FREE);
        }
    }
    return heights;
}

std::vector<Vec4> HairMotion::swings(const SkinDistanceInterface& skin, float padding) const {
    const std::vector<float> heights = heightsOver(skin, padding);
    std::vector<Vec4> swings;
    swings.reserve(m_places.size() * PIECES);
    for (std::size_t start = 0; start < m_places.size(); start += m_nodes) {
        const auto node = [&](std::size_t at) { return Vec4::fromVec3(swung(start + at), heights[start + at]); };
        for (std::size_t at = 0; at + 1 < m_nodes; ++at) {
            const Vec4 from = node(at);
            const Vec4 to = node(at + 1);
            const Vec4 leaves = (to - node(at > 0 ? at - 1 : 0)) * 0.5f;
            const Vec4 arrives = (node(std::min(at + 2, m_nodes - 1)) - from) * 0.5f;
            for (std::size_t piece = 0; piece < PIECES; ++piece) {
                const float t = static_cast<float>(piece) / static_cast<float>(PIECES);
                const Vec4 bend = (to - from) * 3.0f - leaves * 2.0f - arrives;
                const Vec4 twist = (from - to) * 2.0f + leaves + arrives;
                Vec4 swing = from + (leaves + (bend + twist * t) * t) * t;
                swing.w = std::max(swing.w, std::min(from.w, to.w));
                swings.push_back(swing);
            }
        }
        swings.push_back(node(m_nodes - 1));
    }
    return swings;
}

std::size_t HairMotion::swingsPerGuide() const noexcept {
    return m_nodes > 0 ? (m_nodes - 1) * PIECES + 1 : 0;
}

Vec3 HairMotion::swung(std::size_t index) const {
    return m_places[index] - transformPoint(m_head, m_rest[index]);
}

std::span<const Vec3> HairMotion::rest() const noexcept {
    return m_rest;
}

std::size_t HairMotion::nodesPerGuide() const noexcept {
    return m_nodes;
}

}  // namespace MakersDozen::Creator
