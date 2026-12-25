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
constexpr int PASSES = 3;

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
    m_styled = m_rest;
}

void HairMotion::style(const Transform& head) {
    const Quat level = upright(head.rotation);
    for (std::size_t index = 0; index < m_rest.size(); ++index) {
        m_styled[index] =
            index % m_nodes == 0
                ? transformPoint(head, m_rest[index])
                : m_styled[index - 1] +
                      rotate(between(head.rotation, level, m_hangs[index]), m_rest[index] - m_rest[index - 1]);
    }
}

void HairMotion::carry(const Vec3& by) {
    for (Vec3& point : m_rest) {
        point = point + by;
    }
    settle(m_head);
}

void HairMotion::settle(const Transform& head) {
    if (m_nodes > 0) {
        style(head);
    }
    m_places = m_styled;
    m_before = m_places;
    m_head = head;
    m_owed = 0.0f;
}

bool HairMotion::advance(
    float seconds,
    const Transform& head,
    const Vec3& wind,
    std::span<const HairObstacle> obstacles) {
    if (m_nodes == 0) {
        return false;
    }
    if (length(head.translation - m_head.translation) > JUMP) {
        settle(head);
        return true;
    }
    m_owed = std::min(m_owed + seconds, LONGEST_CATCH_UP);
    const int steps = static_cast<int>(m_owed / STEP);
    const Transform from = m_head;
    for (int index = 1; index <= steps; ++index) {
        const float share = static_cast<float>(index) / static_cast<float>(steps);
        step(STEP, partOfTheWay(from, head, share), wind, obstacles, share);
    }
    if (steps > 0) {
        m_head = head;
        m_owed -= STEP * static_cast<float>(steps);
    }
    return steps > 0;
}

void HairMotion::step(
    float seconds,
    const Transform& head,
    const Vec3& wind,
    std::span<const HairObstacle> obstacles,
    float share) {
    m_clock += seconds;
    m_obstacles.assign(obstacles.begin(), obstacles.end());
    for (HairObstacle& obstacle : m_obstacles) {
        obstacle.m_moved = partOfTheWay(obstacle.m_movedBefore, obstacle.m_moved, share);
    }
    m_styledBefore = m_styled;
    style(head);
    const Quat level = upright(head.rotation);
    const float pastHead = 1.0f - std::exp(-RUBBING * seconds);
    const Vec3 fall = Vec3{0.0f, -GRAVITY, 0.0f} * (seconds * seconds);
    const float firm = m_stiffness * m_stiffness;
    const float gusts = AIR + GUSTS * dot(wind, wind);
    for (std::size_t start = 0; start < m_rest.size(); start += m_nodes) {
        const float phase = static_cast<float>(start) * 0.37f;
        const Vec3 air = Vec3{std::sin(m_clock * 1.3f + phase), 0.0f, std::cos(m_clock * 0.9f + phase * 1.7f)} *
                         (gusts * seconds * seconds);
        m_before[start] = m_places[start];
        m_places[start] = transformPoint(head, m_rest[start]);
        Quat turn = head.rotation;
        for (std::size_t at = start + 1; at < start + m_nodes; ++at) {
            const float down = static_cast<float>(at - start) / static_cast<float>(m_nodes - 1);
            const Vec3 styled = m_styled[at];
            const Vec3 carried = styled - m_styledBefore[at];
            const Vec3 moved = m_places[at] - m_before[at];
            const Vec3 blown = wind * seconds;
            const float throughAir = 1.0f - std::exp(-DRAG * length(blown - moved));
            const Vec3 speed = mix(mix(moved, carried, pastHead), blown, throughAir * (1.0f - firm));
            m_before[at] = m_places[at];
            m_places[at] = m_places[at] + speed + (fall + air) * (1.0f - firm);
            const float whole = std::max((0.02f + 0.55f * firm) * (1.0f - down) + 0.22f * firm + 0.0035f, m_holds[at]);
            const Vec3 shaped =
                m_places[at - 1] + rotate(between(turn, level, m_hangs[at]), m_rest[at] - m_rest[at - 1]);
            const float local = 0.05f + 0.55f * m_stiffness * (1.0f - 0.5f * down);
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
