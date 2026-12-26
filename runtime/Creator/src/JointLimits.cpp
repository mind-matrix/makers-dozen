#include "MakersDozen/Creator/JointLimits.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::size_t WAYS = 3;
constexpr std::size_t PARTS = 4;
constexpr float NEGLIGIBLE = 1.0e-4f;

float apart(const JointLimits::Ways& a, const JointLimits::Ways& b) {
    return std::max({std::abs(a.m_bend - b.m_bend), std::abs(a.m_twist - b.m_twist), std::abs(a.m_side - b.m_side)});
}

}  // namespace

std::unique_ptr<JointLimits> JointLimits::create(const ArrayFile& motion, std::size_t jointCount) {
    const auto joints = motion.array<std::uint16_t>("limitJoints");
    const auto frames = motion.array<float>("limitFrames");
    const auto least = motion.array<float>("limitLeast");
    const auto most = motion.array<float>("limitMost");
    if (joints.empty() || frames.size() != joints.size() * PARTS || least.size() != joints.size() * WAYS ||
        most.size() != least.size() ||
        !std::ranges::all_of(joints, [&](std::uint16_t joint) { return joint < jointCount; })) {
        JUNK_LOG_ERROR(TAG, "createJointLimitsFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<JointLimits> limits(new JointLimits());
    for (std::size_t index = 0; index < joints.size(); ++index) {
        const auto frame = frames.subspan(index * PARTS, PARTS);
        const auto waysAt = [&](std::span<const float> values) {
            return Ways{values[index * WAYS], values[index * WAYS + 1], values[index * WAYS + 2]};
        };
        limits->m_limits.push_back(
            {.m_joint = joints[index],
             .m_frame = normalize(Quat{frame[0], frame[1], frame[2], frame[3]}),
             .m_least = waysAt(least),
             .m_most = waysAt(most)});
    }
    return limits;
}

JointLimits::Ways JointLimits::waysOf(const Limit& limit, const Quat& turn) {
    const Quat own = conjugate(limit.m_frame) * turn * limit.m_frame;
    float twist = 2.0f * std::atan2(own.y, own.w);
    twist = std::remainder(twist, 2.0f * std::numbers::pi_v<float>);
    const Quat swing = own * turnAbout(Vec3{0.0f, 1.0f, 0.0f}, -twist);
    const float sine = std::hypot(swing.x, swing.z);
    const float sign = swing.w < 0.0f ? -1.0f : 1.0f;
    const float share = sine > 1.0e-7f ? 2.0f * std::atan2(sine, std::abs(swing.w)) * sign / sine : 2.0f * sign;
    return {.m_bend = swing.x * share, .m_twist = twist, .m_side = swing.z * share};
}

JointLimits::Ways JointLimits::within(const Limit& limit, const Ways& ways) {
    return {
        .m_bend = std::clamp(ways.m_bend, limit.m_least.m_bend, limit.m_most.m_bend),
        .m_twist = std::clamp(ways.m_twist, limit.m_least.m_twist, limit.m_most.m_twist),
        .m_side = std::clamp(ways.m_side, limit.m_least.m_side, limit.m_most.m_side)};
}

std::optional<Vec3> JointLimits::hinge(std::size_t joint) const {
    const auto found = std::ranges::find(m_limits, joint, &Limit::m_joint);
    return found == m_limits.end() ? std::nullopt : std::optional(rotate(found->m_frame, Vec3{1.0f, 0.0f, 0.0f}));
}

void JointLimits::hold(const Limit& limit, Quat& turn) {
    const Ways ways = waysOf(limit, turn);
    const Ways held = within(limit, ways);
    if (apart(ways, held) > NEGLIGIBLE) {
        const Quat swing = turnBy(Vec3{held.m_bend, 0.0f, held.m_side});
        const Quat twist = turnAbout(Vec3{0.0f, 1.0f, 0.0f}, held.m_twist);
        turn = normalize(limit.m_frame * swing * twist * conjugate(limit.m_frame));
    }
}

void JointLimits::hold(std::span<Transform> locals) const {
    for (const Limit& limit : m_limits) {
        hold(limit, locals[limit.m_joint].rotation);
    }
}

void JointLimits::hold(std::size_t joint, Quat& turn) const {
    const auto found = std::ranges::find(m_limits, joint, &Limit::m_joint);
    if (found != m_limits.end()) {
        hold(*found, turn);
    }
}

float JointLimits::beyond(std::span<const Transform> locals) const {
    float furthest = 0.0f;
    for (const Limit& limit : m_limits) {
        const Ways ways = waysOf(limit, locals[limit.m_joint].rotation);
        furthest = std::max(furthest, apart(ways, within(limit, ways)));
    }
    return furthest;
}

}  // namespace MakersDozen::Creator
