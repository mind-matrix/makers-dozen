#include "MakersDozen/Creator/ArmYield.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;
/// How often the arms are pushed out of the body and their paths smoothed, one after the other.
constexpr int PASSES = 6;
/// How many seconds a push is spread over in all passes together, and once more at the end, as the standard deviation
/// of a bell curve.
constexpr float SPREAD_SECONDS = 0.09f;
constexpr float LAST_SPREAD_SECONDS = 0.03f;
/// How far the arms stay away from the body, in metres, for what smoothing and breathing take away.
constexpr float SPARE_ROOM = 0.006f;
/// How far a finger gives way at its first joint before the arm does.
constexpr float THUMB_GIVES = 30.0f * DEGREE;
constexpr float FINGERS_GIVE = 22.0f * DEGREE;

/// Ways out of the body that are one turn together, the deepest counting most.
class Push final {
public:
    /// Adds that the end of `lever`, seen from the joint that turns, has to move by `way`.
    void add(const Vec3& lever, const Vec3& way) {
        const float weight = dot(way, way);
        m_turn = m_turn + cross(lever, way) * (weight / std::max(dot(lever, lever), 1.0e-6f));
        m_weight += weight;
    }

    [[nodiscard]] Vec3 turn() const {
        return m_weight > 0.0f ? m_turn * (1.0f / m_weight) : Vec3{};
    }

private:
    Vec3 m_turn{};
    float m_weight = 0.0f;
};

Vec3 noFurther(const Vec3& turn, float most) {
    const float angle = length(turn);
    return angle > most ? turn * (most / angle) : turn;
}

/// Turns `yield` on until `arm` is out of the body whose joints are at `joints`, as far as one step gets.
void push(const LimbGuard& guard, std::span<const Transform> joints, const SwungArm& arm, ArmYield& yield) {
    const ArmGirth& girth = guard.girth();
    const Quat aside = turnBy(yield.m_arm);
    Push ofArm;
    const auto wayOut = [&](const Vec3& from, float radius, bool leans) {
        return guard.wayOut(
            joints, {.m_centre = arm.m_shoulder + from, .m_radius = radius + SPARE_ROOM, .m_leansOnCloth = leans});
    };
    const auto keepOut = [&](const Vec3& place, float radius, bool leans) {
        const Vec3 from = rotate(aside, place);
        ofArm.add(from, wayOut(from, radius, leans));
    };
    keepOut(arm.m_elbow, girth.m_elbow, true);
    for (const float share : {0.25f, 0.5f, 0.75f}) {
        keepOut(arm.m_elbow + (arm.m_wrist - arm.m_elbow) * share, girth.m_forearm, true);
    }
    keepOut(arm.m_wrist, girth.m_wrist, false);
    keepOut((arm.m_wrist + arm.m_knuckle) * 0.5f, girth.m_hand, false);
    keepOut(arm.m_knuckle, girth.m_hand, false);

    const Quat hand = aside * arm.m_hand;
    for (std::size_t index = 0; index < arm.m_fingers.size(); ++index) {
        const SwungArm::Finger& finger = arm.m_fingers[index];
        Vec3& bent = yield.m_fingers[index];
        const Vec3 base = rotate(aside, finger.m_base);
        const Quat bend = turnBy(bent);
        std::array<Vec3, 3> levers{};
        std::array<Vec3, 3> ways{};
        Push ofFinger;
        for (std::size_t point = 0; point < levers.size(); ++point) {
            levers[point] = rotate(bend, finger.m_points[point]);
            ways[point] = rotate(conjugate(hand), wayOut(base + rotate(hand, levers[point]), finger.m_radius, false));
            ofFinger.add(levers[point], ways[point]);
        }
        const Vec3 turn = ofFinger.turn();
        const bool isThumb = index == 0;
        const Vec3 before = bent;
        bent = noFurther(
            bent + (isThumb ? turn : arm.m_knuckles * dot(turn, arm.m_knuckles)), isThumb ? THUMB_GIVES : FINGERS_GIVE);
        for (std::size_t point = 0; point < levers.size(); ++point) {
            const float depth = length(ways[point]);
            if (depth > 0.0f) {
                const Vec3 out = ways[point] * (1.0f / depth);
                const float left = depth - dot(cross(bent - before, levers[point]), out);
                ofArm.add(base + rotate(hand, levers[point]), rotate(hand, out) * std::max(left, 0.0f));
            }
        }
    }
    yield.m_arm = yield.m_arm + ofArm.turn();
}

bool givesWay(const ArmYields& yields) {
    return std::ranges::any_of(yields, [](const ArmYield& yield) {
        return length(yield.m_arm) > 0.0f ||
               std::ranges::any_of(yield.m_fingers, [](const Vec3& turn) { return length(turn) > 0.0f; });
    });
}

/// `a` plus `b` times `share`.
ArmYields plus(ArmYields a, const ArmYields& b, float share) {
    for (std::size_t side = 0; side < a.size(); ++side) {
        a[side].m_arm = a[side].m_arm + b[side].m_arm * share;
        for (std::size_t finger = 0; finger < LimbGuard::FINGERS; ++finger) {
            a[side].m_fingers[finger] = a[side].m_fingers[finger] + b[side].m_fingers[finger] * share;
        }
    }
    return a;
}

/// Spreads each of `yields` over those beside it by `spread` moments, the standard deviation of a bell curve.
void smoothen(std::vector<ArmYields>& yields, float spread, bool loops) {
    const auto steps = static_cast<int>(std::ceil(spread * spread * 2.0f));
    const float share = spread * spread / (2.0f * static_cast<float>(std::max(steps, 1)));
    std::vector<ArmYields> before;
    for (int step = 0; step < steps; ++step) {
        before = yields;
        const std::size_t count = before.size();
        for (std::size_t at = 0; at < count; ++at) {
            const std::size_t previous = at > 0 ? at - 1 : loops ? count - 1 : 0;
            const std::size_t next = at + 1 < count ? at + 1 : loops ? 0 : at;
            yields[at] =
                plus(plus(plus({}, before[at], 1.0f - 2.0f * share), before[previous], share), before[next], share);
        }
    }
}

}  // namespace

std::vector<ArmYields> yieldsOf(const LimbGuard& guard, std::span<const SwungBody> moments, float apart, bool loops) {
    std::vector<ArmYields> yields(moments.size());
    const float spread = SPREAD_SECONDS / apart / std::sqrt(static_cast<float>(PASSES));
    for (int pass = 0; pass < PASSES; ++pass) {
        for (std::size_t moment = 0; moment < moments.size(); ++moment) {
            for (std::size_t side = 0; side < yields[moment].size(); ++side) {
                push(guard, moments[moment].m_joints, moments[moment].m_arms[side], yields[moment][side]);
            }
        }
        if (std::ranges::none_of(yields, givesWay)) {
            return yields;
        }
        smoothen(yields, spread, loops);
    }
    smoothen(yields, LAST_SPREAD_SECONDS / apart, loops);
    return yields;
}

ArmYields yieldsAt(std::span<const ArmYields> yields, float place, bool loops) {
    if (yields.empty()) {
        return {};
    }
    const auto count = static_cast<float>(yields.size());
    const float held = loops ? place - std::floor(place / count) * count : std::clamp(place, 0.0f, count - 1.0f);
    const auto first = static_cast<std::ptrdiff_t>(held);
    const float past = held - static_cast<float>(first);
    const auto last = static_cast<std::ptrdiff_t>(yields.size()) - 1;
    const auto at = [&](std::ptrdiff_t index) -> const ArmYields& {
        const std::ptrdiff_t wrapped =
            loops ? (index + last + 1) % (last + 1) : std::clamp<std::ptrdiff_t>(index, 0, last);
        return yields[static_cast<std::size_t>(wrapped)];
    };
    const float square = past * past;
    const float cube = square * past;
    ArmYields sum{};
    sum = plus(sum, at(first - 1), -0.5f * cube + square - 0.5f * past);
    sum = plus(sum, at(first), 1.5f * cube - 2.5f * square + 1.0f);
    sum = plus(sum, at(first + 1), -1.5f * cube + 2.0f * square + 0.5f * past);
    return plus(sum, at(first + 2), 0.5f * cube - 0.5f * square);
}

ArmYields blended(const ArmYields& from, const ArmYields& to, float share) {
    return plus(plus({}, from, 1.0f - share), to, share);
}

}  // namespace MakersDozen::Creator
