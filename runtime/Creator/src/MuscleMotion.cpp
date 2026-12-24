#include "MakersDozen/Creator/MuscleMotion.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <optional>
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
constexpr float USUAL_HEIGHT = 1.75f;
/// What is left of the swelling on a body without any strength.
constexpr float LEAST_STRENGTH = 0.25f;
/// Shares of the most a muscle swells: that of one that shortens without any effort, that of one that works without
/// shortening, and how much one that is stretched and slack flattens.
constexpr float SWELLS_SLACK = 0.5f;
constexpr float SWELLS_TENSE = 0.25f;
constexpr float FLATTENS = 0.25f;
/// How long a muscle takes to contract, in seconds.
constexpr float CONTRACTING = 0.07f;
/// How often a muscle swings back and forth in a second, how soon that dies out, and how far it can swing.
constexpr float SHAKES = 6.5f;
constexpr float CALMING = 0.32f;
constexpr float FURTHEST_BEHIND = 0.009f;
constexpr float STEP = 1.0f / 240.0f;
constexpr float LONGEST_CATCH_UP = 0.05f;
constexpr float JUMP = 0.5f;
constexpr float DEGREE = std::numbers::pi_v<float> / 180.0f;
/// The mean effort of a body that rests and of one that works hard, and how many seconds exertion takes to rise and to
/// fall.
constexpr float RESTING = 0.12f;
constexpr float WORKING = 0.34f;
constexpr float EXERTION_RISES = 9.0f;
constexpr float EXERTION_FALLS = 26.0f;

float angleBetween(const Vec3& a, const Vec3& b) {
    return std::atan2(length(cross(a, b)), dot(a, b));
}

/// 0 up to `from`, 1 from `to`, and smooth between.
float rise(float value, float from, float to) {
    const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

/// The same for an angle in radians between limits in degrees.
float ramp(float angle, float from, float to) {
    return rise(angle / DEGREE, from, to);
}

}  // namespace

struct MuscleMotion::Look {
    std::string_view m_name{};
    /// How far it swells on a strong body of `USUAL_HEIGHT` when it is short and works hard, in metres.
    float m_swelling = 0.0f;
    float m_bunching = 0.0f;
    /// How loosely it hangs, from 0, held by bones and sheaths, to 1.
    float m_looseness = 0.0f;
};

const MuscleMotion::Look& MuscleMotion::lookOf(Kind kind) {
    static constexpr std::array<Look, static_cast<std::size_t>(Kind::COUNT)> LOOKS{{
        {.m_name = "biceps", .m_swelling = 0.022f, .m_bunching = 0.42f, .m_looseness = 1.0f},
        {.m_name = "triceps", .m_swelling = 0.015f, .m_bunching = 0.30f, .m_looseness = 1.0f},
        {.m_name = "deltoid", .m_swelling = 0.011f, .m_bunching = 0.30f, .m_looseness = 0.4f},
        {.m_name = "brachioradialis", .m_swelling = 0.008f, .m_bunching = 0.30f, .m_looseness = 0.6f},
        {.m_name = "extensors", .m_swelling = 0.006f, .m_bunching = 0.25f, .m_looseness = 0.6f},
        {.m_name = "flexors", .m_swelling = 0.008f, .m_bunching = 0.25f, .m_looseness = 0.6f},
        {.m_name = "chest", .m_swelling = 0.017f, .m_bunching = 0.35f, .m_looseness = 0.7f},
        {.m_name = "abdomen", .m_swelling = 0.007f, .m_bunching = 0.0f, .m_looseness = 0.2f},
        {.m_name = "oblique", .m_swelling = 0.007f, .m_bunching = 0.0f, .m_looseness = 0.3f},
        {.m_name = "back", .m_swelling = 0.011f, .m_bunching = -0.25f, .m_looseness = 0.4f},
        {.m_name = "trapezius", .m_swelling = 0.010f, .m_bunching = -0.25f, .m_looseness = 0.2f},
        {.m_name = "shoulderBlade", .m_swelling = 0.007f, .m_bunching = 0.20f, .m_looseness = 0.2f},
        {.m_name = "spine", .m_swelling = 0.007f, .m_bunching = 0.0f, .m_looseness = 0.2f},
        {.m_name = "quadriceps", .m_swelling = 0.016f, .m_bunching = 0.20f, .m_looseness = 1.0f},
        {.m_name = "hamstrings", .m_swelling = 0.013f, .m_bunching = 0.25f, .m_looseness = 1.0f},
        {.m_name = "calf", .m_swelling = 0.016f, .m_bunching = 0.30f, .m_looseness = 1.0f},
        {.m_name = "shin", .m_swelling = 0.005f, .m_bunching = 0.0f, .m_looseness = 0.3f},
        {.m_name = "neck", .m_swelling = 0.006f, .m_bunching = 0.0f, .m_looseness = 0.2f},
    }};
    return LOOKS[static_cast<std::size_t>(kind)];
}

std::unique_ptr<MuscleMotion> MuscleMotion::create(const ArrayFile& body, const BodySpace& space) {
    std::unique_ptr<MuscleMotion> motion(new MuscleMotion());
    bool isComplete = true;
    const auto find = [&](const std::string& name) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        isComplete = isComplete && joint.has_value();
        return joint.value_or(0);
    };
    motion->m_pelvis = find("root");
    motion->m_waist = find("spine04");
    motion->m_chest = find("spine01");
    motion->m_head = find("head");
    for (std::size_t side = 0; side < motion->m_sides.size(); ++side) {
        const std::string end = side == 0 ? ".L" : ".R";
        motion->m_sides[side] = {
            .m_shoulder = find("upperarm01" + end),
            .m_elbow = find("lowerarm01" + end),
            .m_wrist = find("wrist" + end),
            .m_hip = find("upperleg01" + end),
            .m_knee = find("lowerleg01" + end),
            .m_ankle = find("foot" + end),
            .m_toes = find("toe3-1" + end)};
    }
    for (const std::string& name : body.lines("muscles")) {
        const std::size_t point = name.find('.');
        Kind kind = Kind::BICEPS;
        while (kind != Kind::COUNT && lookOf(kind).m_name != std::string_view(name).substr(0, point)) {
            kind = static_cast<Kind>(static_cast<std::size_t>(kind) + 1);
        }
        if (kind == Kind::COUNT || point == std::string::npos) {
            JUNK_LOG_ERROR(TAG, "createMusclesFailed: reason=unknownMuscle, name=", name);
            return nullptr;
        }
        const std::size_t side = name.ends_with(".L") ? 0 : 1;
        const Side& joints = motion->m_sides[side];
        std::array<std::size_t, 2> limb{motion->m_chest, motion->m_head};
        switch (kind) {
            case Kind::BICEPS:
            case Kind::TRICEPS:
            case Kind::DELTOID:
                limb = {joints.m_shoulder, joints.m_elbow};
                break;
            case Kind::BRACHIORADIALIS:
            case Kind::EXTENSORS:
            case Kind::FLEXORS:
                limb = {joints.m_elbow, joints.m_wrist};
                break;
            case Kind::QUADRICEPS:
            case Kind::HAMSTRINGS:
                limb = {joints.m_hip, joints.m_knee};
                break;
            case Kind::CALF:
            case Kind::SHIN:
                limb = {joints.m_knee, joints.m_ankle};
                break;
            case Kind::ABDOMEN:
            case Kind::OBLIQUE:
            case Kind::SPINE:
                limb = {motion->m_waist, motion->m_chest};
                break;
            case Kind::CHEST:
            case Kind::BACK:
            case Kind::TRAPEZIUS:
            case Kind::SHOULDER_BLADE:
                limb = {motion->m_chest, joints.m_shoulder};
                break;
            case Kind::NECK:
            case Kind::COUNT:
                break;
        }
        motion->m_muscles.push_back({.m_kind = kind, .m_side = side, .m_limb = limb});
    }
    if (!isComplete || motion->m_muscles.empty()) {
        JUNK_LOG_ERROR(TAG, "createMusclesFailed: reason=data");
        return nullptr;
    }
    return motion;
}

void MuscleMotion::shape(const BodyShape& body, float strength) {
    m_joints = body.m_joints;
    m_scale = body.m_height / USUAL_HEIGHT;
    m_strength = LEAST_STRENGTH + (1.0f - LEAST_STRENGTH) * strength;
    for (Muscle& muscle : m_muscles) {
        muscle.m_middle = (m_joints[muscle.m_limb[0]] + m_joints[muscle.m_limb[1]]) * 0.5f;
    }
    m_settles = true;
}

MuscleMotion::Bends MuscleMotion::bendsOf(std::size_t side, std::span<const Transform> moved) const {
    const Side& joints = m_sides[side];
    const auto at = [&](std::size_t joint) { return transformPoint(moved[joint], m_joints[joint]); };
    const Vec3 upperArm = at(joints.m_elbow) - at(joints.m_shoulder);
    const Vec3 thigh = at(joints.m_knee) - at(joints.m_hip);
    const Vec3 shin = at(joints.m_ankle) - at(joints.m_knee);
    const Vec3 foot = at(joints.m_toes) - at(joints.m_ankle);
    const Vec3 shinAtRest = m_joints[joints.m_ankle] - m_joints[joints.m_knee];
    const Vec3 footAtRest = m_joints[joints.m_toes] - m_joints[joints.m_ankle];
    const Vec3 forward = rotate(moved[m_pelvis].rotation, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 down = rotate(moved[m_pelvis].rotation, Vec3{0.0f, -1.0f, 0.0f});
    const Vec3 below = rotate(moved[m_chest].rotation, Vec3{0.0f, -1.0f, 0.0f});
    const Vec3 ahead = rotate(moved[m_chest].rotation, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 left = rotate(moved[m_chest].rotation, Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 looking = rotate(moved[m_head].rotation, Vec3{0.0f, 0.0f, 1.0f});
    const float headLeft = std::atan2(dot(looking, left), dot(looking, ahead));
    const float outwards = side == 0 ? 1.0f : -1.0f;
    const Vec3 arm = normalize(upperArm);
    const Quat trunk = conjugate(moved[m_pelvis].rotation) * moved[m_chest].rotation;
    const float sign = trunk.w < 0.0f ? -2.0f : 2.0f;
    return {
        .m_elbow = angleBetween(upperArm, at(joints.m_wrist) - at(joints.m_elbow)),
        .m_armRaised = angleBetween(upperArm, below),
        .m_armInwards = -dot(arm, left) * outwards,
        .m_armAhead = dot(arm, ahead),
        .m_trunkForward = trunk.x * sign,
        .m_trunkAside = -trunk.z * sign * outwards,
        .m_trunkAway = -trunk.y * sign * outwards,
        .m_thighForward = std::atan2(dot(thigh, forward), dot(thigh, down)),
        .m_knee = angleBetween(thigh, shin),
        .m_ankleStretched = angleBetween(shinAtRest, footAtRest) - angleBetween(shin, foot),
        .m_headAway = side == 0 ? -headLeft : headLeft};
}

float MuscleMotion::shortening(Kind kind, const Bends& bends) {
    switch (kind) {
        case Kind::BICEPS:
        case Kind::BRACHIORADIALIS:
            return ramp(bends.m_elbow, 25.0f, 115.0f);
        case Kind::TRICEPS:
            return 0.5f * (1.0f - ramp(bends.m_elbow, 5.0f, 50.0f)) - ramp(bends.m_elbow, 50.0f, 125.0f);
        case Kind::DELTOID:
            return ramp(bends.m_armRaised, 25.0f, 100.0f);
        case Kind::FLEXORS:
        case Kind::EXTENSORS:
            return 0.6f * ramp(bends.m_elbow, 20.0f, 100.0f);
        case Kind::CHEST:
            return rise(bends.m_armInwards + 0.5f * bends.m_armAhead, -0.35f, 0.75f) -
                   rise(-bends.m_armInwards - 0.5f * bends.m_armAhead, 0.55f, 1.0f);
        case Kind::ABDOMEN:
            return ramp(bends.m_trunkForward, 4.0f, 40.0f) - ramp(-bends.m_trunkForward, 2.0f, 22.0f);
        case Kind::OBLIQUE:
            return std::max(ramp(bends.m_trunkAside, 2.0f, 22.0f), ramp(bends.m_trunkAway, 4.0f, 34.0f)) -
                   ramp(-bends.m_trunkAside, 2.0f, 22.0f);
        case Kind::BACK:
            return rise(-bends.m_armAhead, 0.1f, 0.7f) - ramp(bends.m_armRaised, 60.0f, 150.0f);
        case Kind::TRAPEZIUS:
        case Kind::SHOULDER_BLADE:
            return std::max(ramp(bends.m_armRaised, 55.0f, 140.0f), rise(-bends.m_armAhead, 0.1f, 0.7f));
        case Kind::SPINE:
            return ramp(-bends.m_trunkForward, 2.0f, 22.0f) - ramp(bends.m_trunkForward, 8.0f, 50.0f);
        case Kind::QUADRICEPS:
            return ramp(bends.m_thighForward, 8.0f, 70.0f) - ramp(bends.m_knee, 45.0f, 120.0f);
        case Kind::HAMSTRINGS:
            return ramp(bends.m_knee, 25.0f, 100.0f) - ramp(bends.m_thighForward, 30.0f, 90.0f);
        case Kind::CALF:
            return ramp(bends.m_ankleStretched, 4.0f, 32.0f) - ramp(-bends.m_ankleStretched, 5.0f, 25.0f);
        case Kind::SHIN:
            return ramp(-bends.m_ankleStretched, 2.0f, 20.0f);
        case Kind::NECK:
            return ramp(bends.m_headAway, 8.0f, 45.0f);
        case Kind::COUNT:
            break;
    }
    return 0.0f;
}

void MuscleMotion::advance(float seconds, std::span<const Transform> moved, std::span<const float> efforts) {
    const std::array bends{bendsOf(0, moved), bendsOf(1, moved)};
    const float follows = 1.0f - std::exp(-seconds / CONTRACTING);
    const float stiffness = std::pow(2.0f * std::numbers::pi_v<float> * SHAKES, 2.0f);
    const float drag = 2.0f * CALMING * std::sqrt(stiffness);
    const float caughtUp = std::min(seconds, LONGEST_CATCH_UP);
    const int steps = std::max(static_cast<int>(std::ceil(caughtUp / STEP)), 1);
    const float step = caughtUp / static_cast<float>(steps);
    for (std::size_t index = 0; index < m_muscles.size(); ++index) {
        Muscle& muscle = m_muscles[index];
        const float shorter = shortening(muscle.m_kind, bends[muscle.m_side]);
        const Vec3 carried = transformPoint(moved[muscle.m_limb[0]], muscle.m_middle);
        if (m_settles || length(carried - muscle.m_carried) > JUMP) {
            muscle.m_shortening = shorter;
            muscle.m_tension = efforts[index];
            muscle.m_carried = carried;
            muscle.m_place = carried;
            muscle.m_velocity = {};
        }
        muscle.m_shortening += (shorter - muscle.m_shortening) * follows;
        muscle.m_tension += (efforts[index] - muscle.m_tension) * follows;
        const Vec3 before = muscle.m_carried;
        const Vec3 carriedVelocity = seconds > 0.0f ? (carried - before) * (1.0f / seconds) : Vec3{};
        for (int at = 1; at <= steps; ++at) {
            const Vec3 now = before + (carried - before) * (static_cast<float>(at) / static_cast<float>(steps));
            const Vec3 pull = (now - muscle.m_place) * stiffness + (carriedVelocity - muscle.m_velocity) * drag;
            muscle.m_velocity = muscle.m_velocity + pull * step;
            muscle.m_place = muscle.m_place + muscle.m_velocity * step;
        }
        muscle.m_carried = carried;
        const Vec3 behind = muscle.m_place - carried;
        const float far = length(behind);
        if (far > FURTHEST_BEHIND * m_scale) {
            muscle.m_place = carried + behind * (FURTHEST_BEHIND * m_scale / far);
        }
    }
    const float worked = std::accumulate(efforts.begin(), efforts.end(), 0.0f) / static_cast<float>(efforts.size());
    const float goal = rise(worked, RESTING, WORKING);
    m_exertion +=
        (goal - m_exertion) * (1.0f - std::exp(-seconds / (goal > m_exertion ? EXERTION_RISES : EXERTION_FALLS)));
    m_settles = false;
}

float MuscleMotion::swelling(std::size_t muscle) const {
    const Muscle& shown = m_muscles[muscle];
    const float shorter = std::max(shown.m_shortening, 0.0f);
    const float tense = shown.m_tension;
    const float share = SWELLS_SLACK * shorter * (1.0f - tense) +
                        (SWELLS_TENSE + (1.0f - SWELLS_TENSE) * shorter) * tense +
                        FLATTENS * std::min(shown.m_shortening, 0.0f) * (1.0f - tense);
    return share * lookOf(shown.m_kind).m_swelling * m_strength * m_scale;
}

float MuscleMotion::bunching(std::size_t muscle) const {
    return lookOf(m_muscles[muscle].m_kind).m_bunching * std::max(m_muscles[muscle].m_shortening, 0.0f);
}

float MuscleMotion::tension(std::size_t muscle) const {
    return m_muscles[muscle].m_tension;
}

float MuscleMotion::exertion() const noexcept {
    return m_exertion;
}

Vec3 MuscleMotion::behind(std::size_t muscle) const {
    return (m_muscles[muscle].m_place - m_muscles[muscle].m_carried) * lookOf(m_muscles[muscle].m_kind).m_looseness;
}

std::size_t MuscleMotion::size() const noexcept {
    return m_muscles.size();
}

}  // namespace MakersDozen::Creator
