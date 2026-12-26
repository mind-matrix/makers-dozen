#include "MakersDozen/Creator/Animator.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Noise.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Animation::ActiveClip;
using Junk::Animation::BASE_LAYER;
using Junk::Animation::FadeCurve;
using Junk::Animation::LayerBlend;
using Junk::Animation::LayerId;
using Junk::Animation::LayerOptions;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float PI = std::numbers::pi_v<float>;
constexpr float DEGREE = PI / 180.0f;
constexpr Vec3 X_AXIS{1.0f, 0.0f, 0.0f};
constexpr Vec3 Y_AXIS{0.0f, 1.0f, 0.0f};
constexpr Vec3 Z_AXIS{0.0f, 0.0f, 1.0f};
constexpr std::array<std::string_view, 2> SIDES{".L", ".R"};
constexpr std::array<float, 2> SIDE_SIGNS{1.0f, -1.0f};

constexpr float FADE_SECONDS = 0.32f;
constexpr float BREATH_SECONDS = 3.9f;
constexpr float BLINK_CLOSES = 0.075f;
constexpr float BLINK_STAYS = 0.035f;
constexpr float BLINK_OPENS = 0.17f;
constexpr float RELAXED_LIDS = 0.13f;
constexpr float UPPER_LID_SHARE = 0.88f;
constexpr float HEAD_YAW_LIMIT = 0.72f;
constexpr float HEAD_PITCH_LIMIT = 0.38f;
constexpr float EYE_YAW_LIMIT = 0.52f;
constexpr float EYE_PITCH_LIMIT = 0.34f;
constexpr float SIGHT_LIMIT = 1.9f;
constexpr float LONGEST_REACH = 0.9985f;
constexpr float TYPICAL_LEG = 0.80f;
/// How high over the floor, in leg lengths, a foot no longer pulls the hips down.
constexpr float OFF_THE_FLOOR = 0.04f;
constexpr float PALM_MIDDLE = 0.62f;
constexpr float PALM_THICKNESS = 0.012f;
constexpr float PALM_SWING = 0.135f;
/// How far the jaw is turned where the lips just meet, and where the mouth is open, in radians.
constexpr float LIPS_MEET = -1.3f * DEGREE;
constexpr float JAW_OPENS = 11.0f * DEGREE;
/// How many moments of a clip the arms are kept out of the body at.
constexpr float MOMENTS_A_SECOND = 30.0f;
constexpr std::size_t FEWEST_MOMENTS = 8;
constexpr std::size_t MOST_MOMENTS = 64;

float ease(float t) {
    const float held = std::clamp(t, 0.0f, 1.0f);
    return held * held * (3.0f - 2.0f * held);
}

float approach(float value, float goal, float rate, float seconds) {
    return goal + (value - goal) * std::exp(-rate * seconds);
}

/// The turn by `yaw` about the vertical, then `pitch` upwards.
Quat facing(float yaw, float pitch) {
    return turnAbout(Y_AXIS, yaw) * turnAbout(X_AXIS, -pitch);
}

}  // namespace

Animator::Animator(const BodySpace& space, const MotionLibrary& library) :
        m_space(space),
        m_library(library),
        m_locals(space.jointCount()),
        m_globals(space.jointCount()),
        m_pose(nodeCount(library.rig().m_nodes)),
        m_efforts(library.rig().m_muscleCount) {
}

std::unique_ptr<Animator> Animator::create(const BodySpace& space, const MotionLibrary& library) {
    std::unique_ptr<Animator> animator(new Animator(space, library));
    bool complete = true;
    const auto find = [&](std::string_view name) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        if (!joint.has_value()) {
            JUNK_LOG_ERROR(TAG, "createAnimatorFailed: reason=noJoint, joint=", name);
            complete = false;
        }
        return joint.value_or(0);
    };
    Named& named = animator->m_named;
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const auto sided = [&](std::string_view name) { return find(std::string(name) + std::string(SIDES[side])); };
        named.m_legs[side] = {.m_from = sided("upperleg01"), .m_hinge = sided("lowerleg01"), .m_end = sided("foot")};
        named.m_arms[side] = {.m_from = sided("upperarm01"), .m_hinge = sided("lowerarm01"), .m_end = sided("wrist")};
        for (Reach* limb : {&named.m_legs[side], &named.m_arms[side]}) {
            const std::optional<Vec3> axis = library.limits().hinge(limb->m_hinge);
            complete = complete && axis.has_value();
            limb->m_axis = axis.value_or(X_AXIS);
        }
        named.m_toes[side] = sided("toe2-1");
        named.m_knuckle[side] = sided("finger3-1");
        named.m_clavicle[side] = sided("clavicle");
        named.m_eye[side] = sided("eye");
        named.m_lidUpper[side] = sided("lidUpper");
        named.m_lidLower[side] = sided("lidLower");
        for (std::size_t finger = 0; finger < LimbGuard::FINGERS; ++finger) {
            for (std::size_t joint = 0; joint < named.m_fingers[side][finger].size(); ++joint) {
                const std::string name = "finger" + std::to_string(finger + 1) + "-" + std::to_string(joint + 1);
                named.m_fingers[side][finger][joint] = sided(name);
            }
        }
        named.m_mouthCorner[side] = sided("mouthCorner");
        named.m_cheek[side] = sided("cheek");
        named.m_browInner[side] = sided("browInner");
        named.m_browOuter[side] = sided("browOuter");
    }
    animator->m_player = Junk::Animation::Animator::create(library.clips(), nodeCount(library.rig().m_nodes));
    complete = complete && animator->m_player != nullptr && animator->m_player->play(0);
    named.m_jaw = find("jaw");
    named.m_head = find("head");
    named.m_neck = find("neck02");
    named.m_chest = find("spine01");
    named.m_waist = find("spine03");
    animator->m_shown = animator->m_expression;
    animator->m_guard = LimbGuard::create(space);
    return complete && animator->m_guard != nullptr ? std::move(animator) : nullptr;
}

void Animator::setBody(const BodyShape& body, const Soles& soles, std::span<const WornCloth> clothes) {
    m_rest = body.m_joints;
    m_height = body.m_height;
    m_soles = soles;
    m_ground = soles.ground();
    m_eyes = body.m_eyes;
    m_guard->measure(body, clothes);
    m_isNewBody = !m_yields.empty();
    m_yields.assign(m_library.clipCount() * 2, {});
}

void Animator::play(std::size_t clip, bool loops) {
    const std::optional<ActiveClip> active = m_player->activeClips(BASE_LAYER)[0];
    m_performed = loops ? std::nullopt : std::optional(clip);
    if (loops) {
        m_restingClip = clip;
        if (active.has_value() && active->m_clip == clip && active->m_loop) {
            return;
        }
    }
    m_player->crossFade(
        static_cast<std::uint32_t>(clip), FADE_SECONDS, {.m_loop = loops, .m_fadeCurve = FadeCurve::SMOOTH});
}

void Animator::setExpression(const Expression& expression) noexcept {
    m_expression = expression;
}

void Animator::setViewer(const Vec3& viewer) noexcept {
    m_viewer = viewer;
}

void Animator::setPaused(bool paused) noexcept {
    m_paused = paused;
}

void Animator::advance(float seconds) {
    const float passed = m_paused ? 0.0f : seconds;
    m_clock += passed;
    advanceClips(passed);
    advanceBlink(passed);
    advanceGaze(seconds);
    strike(1.0f);
    clearArms();
    lookAround();
    holdJoints();
    carryFlesh();
}

void Animator::holdJoints() {
    m_library.limits().hold(m_locals);
    place(0);
}

void Animator::carryFlesh() {
    m_space.flesh().carry(m_globals, m_rest, m_height / m_space.templateHeight(), m_locals);
    place(m_space.flesh().first());
}

void Animator::strike(float breath) {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    for (std::size_t joint = 0; joint < m_locals.size(); ++joint) {
        const Vec3 offset =
            parents[joint] < 0 ? m_rest[joint] : m_rest[joint] - m_rest[static_cast<std::size_t>(parents[joint])];
        m_locals[joint] = Transform{.translation = offset};
    }
    for (std::size_t joint = 0; joint < m_locals.size(); ++joint) {
        m_locals[joint].rotation = m_pose[joint].rotation;
    }
    m_locals[0].translation = m_rest[0] + m_pose[0].translation * legLength(0);
    breathe(breath);
    showFace();
    place(0);
    plantFeet();
    joinPalms();
}

void Animator::advanceClips(float seconds) {
    m_player->update(seconds);
    const std::optional<ActiveClip> active = m_player->activeClips(BASE_LAYER)[0];
    if (m_performed.has_value() && active.has_value() && active->m_clip == *m_performed &&
        active->m_time > m_library.duration(*m_performed) - FADE_SECONDS) {
        play(m_restingClip, true);
    }
    if (!std::exchange(m_isNewBody, false)) {
        m_shownYields = yieldsNow();
    }
    const MotionRig& rig = m_library.rig();
    m_pose.assign(nodeCount(rig.m_nodes), Transform{});
    m_player->sample(m_pose);
    m_efforts.resize(rig.m_muscleCount);
    for (std::size_t muscle = 0; muscle < m_efforts.size(); ++muscle) {
        m_efforts[muscle] = m_pose[rig.m_muscles + muscle].translation.x;
    }
}

ArmYields Animator::yieldsNow() {
    ArmYields shown{};
    for (std::uint32_t index = 0; index < m_player->layerCount(); ++index) {
        const LayerId layer{index};
        const auto active = m_player->activeClips(layer);
        const std::optional<LayerOptions> options = m_player->layerOptions(layer);
        if (!active[0].has_value() || !options.has_value() || options->m_blend == LayerBlend::ADDITIVE) {
            continue;
        }
        ArmYields own = yieldsOfClip(*active[0]);
        if (active[1].has_value()) {
            own = blended(own, yieldsOfClip(*active[1]), active[1]->m_share);
        }
        for (std::size_t side = 0; side < SIDES.size(); ++side) {
            const auto arm = static_cast<std::uint32_t>(m_named.m_arms[side].m_from);
            if (m_library.moves(active[0]->m_clip, arm)) {
                const float share = options->m_mask == nullptr ? 1.0f : options->m_mask->m_weights[arm];
                shown[side] = blended(shown, own, share * options->m_weight)[side];
            }
        }
    }
    return shown;
}

void Animator::advanceBlink(float seconds) {
    m_blinkTime += seconds;
    m_nextBlink -= seconds;
    if (m_nextBlink <= 0.0f) {
        m_blinkTime = 0.0f;
        ++m_draws;
        const bool twice = scatter(m_draws, 1) < 0.14f;
        m_nextBlink = twice ? 0.36f : 2.0f + 4.2f * scatter(m_draws, 2);
    }
    const float closing = ease(m_blinkTime / BLINK_CLOSES);
    const float opening = ease((m_blinkTime - BLINK_CLOSES - BLINK_STAYS) / BLINK_OPENS);
    m_lids = closing * (1.0f - opening);
}

void Animator::advanceGaze(float seconds) {
    const float passed = m_paused ? 0.0f : seconds;
    m_nextGlance -= passed;
    m_nextDart -= passed;
    if (m_nextGlance <= 0.0f) {
        ++m_draws;
        m_looksAtViewer = m_looksAtViewer ? scatter(m_draws, 3) < 0.45f : true;
        m_nextGlance = m_looksAtViewer ? 3.0f + 4.0f * scatter(m_draws, 4) : 0.8f + 1.4f * scatter(m_draws, 4);
        m_glance = {scatterAround(m_draws, 5) * 0.42f, scatterAround(m_draws, 6) * 0.12f - 0.02f};
        if (scatter(m_draws, 7) < 0.4f) {
            m_nextBlink = std::min(m_nextBlink, 0.02f);
        }
    }
    if (m_nextDart <= 0.0f) {
        ++m_draws;
        m_dart = {scatterAround(m_draws, 8) * 0.022f, scatterAround(m_draws, 9) * 0.014f};
        m_nextDart = 0.35f + 1.3f * scatter(m_draws, 10);
    }
    m_shown.m_smile = approach(m_shown.m_smile, m_expression.m_smile, 6.0f, seconds);
    m_shown.m_browRaise = approach(m_shown.m_browRaise, m_expression.m_browRaise, 6.0f, seconds);
    m_shown.m_browFurrow = approach(m_shown.m_browFurrow, m_expression.m_browFurrow, 6.0f, seconds);
    m_shown.m_squint = approach(m_shown.m_squint, m_expression.m_squint, 6.0f, seconds);
    m_shown.m_jawOpen = approach(m_shown.m_jawOpen, m_expression.m_jawOpen, 6.0f, seconds);

    std::array<float, 2> wanted{};
    if (!m_globals.empty() && m_globals[m_named.m_chest].rotation != Quat{0.0f, 0.0f, 0.0f, 0.0f}) {
        const Transform& chest = m_globals[m_named.m_chest];
        const Vec3 eyes = (m_globals[m_named.m_eye[0]].translation + m_globals[m_named.m_eye[1]].translation) * 0.5f;
        const Vec3 way = rotate(conjugate(chest.rotation), m_viewer - eyes);
        const float yaw = std::atan2(way.x, way.z);
        const float pitch = std::atan2(way.y, std::hypot(way.x, way.z));
        if (std::abs(yaw) < SIGHT_LIMIT && m_looksAtViewer) {
            wanted = {yaw, pitch};
        } else {
            wanted = {
                std::clamp(yaw, -0.5f, 0.5f) * (std::abs(yaw) < SIGHT_LIMIT ? 1.0f : 0.0f) + m_glance[0], m_glance[1]};
        }
    }
    const std::array<float, 2> headGoal{
        std::clamp(wanted[0] * 0.62f, -HEAD_YAW_LIMIT, HEAD_YAW_LIMIT),
        std::clamp(wanted[1] * 0.45f, -HEAD_PITCH_LIMIT, HEAD_PITCH_LIMIT)};
    for (std::size_t axis = 0; axis < 2; ++axis) {
        m_headTurn[axis] = approach(m_headTurn[axis], headGoal[axis], 3.4f, seconds);
        const float limit = axis == 0 ? EYE_YAW_LIMIT : EYE_PITCH_LIMIT;
        const float goal = std::clamp(wanted[axis] - m_headTurn[axis] + m_dart[axis], -limit, limit);
        m_eyeTurn[axis] = approach(m_eyeTurn[axis], goal, 26.0f, seconds);
    }
}

void Animator::breathe(float share) {
    const float breath = std::sin(m_clock / BREATH_SECONDS * 2.0f * PI) * share;
    const float sway = (std::sin(m_clock * 0.47f) * 0.6f + std::sin(m_clock * 0.31f + 1.3f) * 0.4f) * share;
    const auto lean = [&](std::size_t joint, const Vec3& axis, float degrees) {
        m_locals[joint].rotation = m_locals[joint].rotation * turnAbout(axis, degrees * DEGREE);
    };
    lean(m_named.m_chest, X_AXIS, -0.75f * breath);
    lean(m_named.m_waist, X_AXIS, 0.30f * breath);
    lean(m_named.m_waist, Z_AXIS, 0.45f * sway);
    lean(m_named.m_neck, X_AXIS, 0.45f * breath);
    lean(m_named.m_neck, Z_AXIS, -0.35f * sway);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        lean(m_named.m_clavicle[side], Z_AXIS, 0.9f * breath * SIDE_SIGNS[side]);
    }
}

float Animator::legLength(std::size_t side) const {
    return m_rest[m_named.m_legs[side].m_from].y - m_rest[m_named.m_legs[side].m_end].y;
}

float Animator::lowestUnder(std::size_t side) const {
    const std::size_t ankle = m_named.m_legs[side].m_end;
    const std::size_t toes = m_named.m_toes[side];
    const Vec3 bend = rotate(m_globals[ankle].rotation, m_rest[toes] - m_rest[ankle]);
    float lowest = m_soles.m_points[side].empty() ? m_ground - m_rest[ankle].y : 0.0f;
    for (const Vec3& point : m_soles.m_points[side]) {
        const Vec3 turned = point.z > m_rest[toes].z ? bend + rotate(m_globals[toes].rotation, point - m_rest[toes])
                                                     : rotate(m_globals[ankle].rotation, point - m_rest[ankle]);
        lowest = std::min(lowest, turned.y);
    }
    return lowest;
}

void Animator::lowerHips(const std::array<Vec3, 2>& goals) {
    float drop = 0.0f;
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Reach& leg = m_named.m_legs[side];
        const Vec3 hip = m_globals[leg.m_from].translation;
        const Vec3 way = goals[side] - hip;
        const float longest = LONGEST_REACH * (length(m_rest[leg.m_hinge] - m_rest[leg.m_from]) +
                                               length(m_rest[leg.m_end] - m_rest[leg.m_hinge]));
        const float below = std::sqrt(std::max(longest * longest - way.x * way.x - way.z * way.z, 0.0f));
        const float stands = 1.0f - ease(m_pose[m_library.rig().m_ankles[side]].translation.y / OFF_THE_FLOOR);
        drop = std::max(drop, (-way.y - below) * stands);
    }
    m_locals[0].translation.y -= drop;
    place(0);
}

void Animator::plantFeet() {
    std::array<Vec3, 2> goals{};
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Vec3 hip = m_rest[m_named.m_legs[side].m_from];
        const Vec3 planted = m_pose[m_library.rig().m_ankles[side]].translation * legLength(side);
        goals[side] = {hip.x + planted.x, m_ground + planted.y - lowestUnder(side), hip.z + planted.z};
    }
    lowerHips(goals);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        reach(m_named.m_legs[side], goals[side]);
    }
}

void Animator::joinPalms() {
    const Vec3 palmsHeld = m_pose[m_library.rig().m_palms].translation;
    if (palmsHeld.y <= 0.0f) {
        return;
    }
    const Transform chest = m_globals[m_named.m_chest];
    const float size = legLength(0) / TYPICAL_LEG;
    std::array<Vec3, 2> palms{};
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Vec3 wrist = m_globals[m_named.m_arms[side].m_end].translation;
        const Vec3 palm = wrist + (m_globals[m_named.m_knuckle[side]].translation - wrist) * PALM_MIDDLE;
        palms[side] = rotate(conjugate(chest.rotation), palm - chest.translation);
    }
    const Vec3 middle = (palms[0] + palms[1]) * 0.5f;
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const float apart = (PALM_THICKNESS + PALM_SWING * palmsHeld.x) * size;
        const Vec3 goal{SIDE_SIGNS[side] * apart, middle.y, middle.z};
        const Vec3 moved = rotate(chest.rotation, (goal - palms[side]) * palmsHeld.y);
        const Reach& arm = m_named.m_arms[side];
        reach(arm, m_globals[arm.m_end].translation + moved);
    }
}

SwungBody Animator::swung() const {
    SwungBody body{.m_joints = m_globals};
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        SwungArm& arm = body.m_arms[side];
        const Reach& joints = m_named.m_arms[side];
        arm.m_shoulder = m_globals[joints.m_from].translation;
        arm.m_elbow = m_globals[joints.m_hinge].translation - arm.m_shoulder;
        arm.m_wrist = m_globals[joints.m_end].translation - arm.m_shoulder;
        arm.m_knuckle = m_globals[m_named.m_knuckle[side]].translation - arm.m_shoulder;
        arm.m_hand = m_globals[joints.m_end].rotation;
        const Quat toHand = conjugate(arm.m_hand);
        const auto& fingers = m_named.m_fingers[side];
        arm.m_knuckles =
            normalize(rotate(toHand, m_globals[fingers.back()[0]].translation - m_globals[fingers[1][0]].translation));
        for (std::size_t finger = 0; finger < fingers.size(); ++finger) {
            const FingerEnd& end = m_guard->fingerEnds()[finger];
            const Vec3 tip{end.m_tip.x * SIDE_SIGNS[side], end.m_tip.y, end.m_tip.z};
            const Vec3 base = m_globals[fingers[finger][0]].translation;
            const auto fromBase = [&](const Vec3& place) { return rotate(toHand, place - base); };
            arm.m_fingers[finger] = {
                .m_base = base - arm.m_shoulder,
                .m_points =
                    {fromBase(m_globals[fingers[finger][1]].translation),
                     fromBase(m_globals[fingers[finger][2]].translation),
                     fromBase(transformPoint(m_globals[fingers[finger][2]], tip))},
                .m_radius = end.m_radius};
        }
    }
    return body;
}

std::size_t Animator::momentsOf(std::size_t clip) const {
    const auto wanted = static_cast<std::size_t>(std::ceil(m_library.duration(clip) * MOMENTS_A_SECOND));
    return std::clamp(wanted, FEWEST_MOMENTS, MOST_MOMENTS);
}

float Animator::apart(std::size_t clip, bool loops) const {
    return m_library.duration(clip) / static_cast<float>(momentsOf(clip) - (loops ? 0 : 1));
}

ArmYields Animator::yieldsOfClip(const ActiveClip& active) {
    const std::size_t clip = active.m_clip;
    const bool loops = active.m_loop;
    std::vector<ArmYields>& yields = m_yields[clip * 2 + (loops ? 1 : 0)];
    if (yields.empty()) {
        std::vector<SwungBody> moments;
        for (std::size_t moment = 0; moment < momentsOf(clip); ++moment) {
            m_library.sample(clip, static_cast<float>(moment) * apart(clip, loops), loops, m_pose);
            strike(0.0f);
            moments.push_back(swung());
        }
        yields = yieldsOf(*m_guard, moments, apart(clip, loops), loops);
    }
    return yieldsAt(yields, active.m_time / apart(clip, loops), loops);
}

void Animator::clearArms() {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const auto turn = [&](std::size_t joint, const Quat& by) {
        const Quat parent = m_globals[static_cast<std::size_t>(parents[joint])].rotation;
        m_locals[joint].rotation = normalize(conjugate(parent) * by * m_globals[joint].rotation);
    };
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const float share = 1.0f - std::clamp(m_pose[m_library.rig().m_hands[side]].translation.x, 0.0f, 1.0f);
        const Quat hand = m_globals[m_named.m_arms[side].m_end].rotation;
        for (std::size_t finger = 0; finger < LimbGuard::FINGERS; ++finger) {
            const Vec3 aside = m_shownYields[side].m_fingers[finger] * share;
            turn(m_named.m_fingers[side][finger][0], turnBy(rotate(hand, aside)));
        }
        turn(m_named.m_arms[side].m_from, turnBy(m_shownYields[side].m_arm * share));
    }
    place(std::min(m_named.m_arms[0].m_from, m_named.m_arms[1].m_from));
}

void Animator::reach(const Reach& limb, const Vec3& goal) {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const auto parentTurn = [&](std::size_t joint) {
        return m_globals[static_cast<std::size_t>(parents[joint])].rotation;
    };
    const Quat endTurn = m_globals[limb.m_end].rotation;
    const Vec3 from = m_globals[limb.m_from].translation;
    const Vec3 upper = m_globals[limb.m_hinge].translation - from;
    const Vec3 lower = m_globals[limb.m_end].translation - m_globals[limb.m_hinge].translation;
    const float upperLength = length(upper);
    const float lowerLength = length(lower);
    const float distance = std::min(length(goal - from), (upperLength + lowerLength) * LONGEST_REACH);
    const Vec3 hinge = normalize(rotate(m_globals[limb.m_hinge].rotation, limb.m_axis));
    const float along = dot(upper, hinge) * dot(lower, hinge);
    const float ahead = dot(upper, lower) - along;
    const float aside = dot(upper, cross(hinge, lower));
    const float wanted = 0.5f * (distance * distance - upperLength * upperLength - lowerLength * lowerLength) - along;
    const float straight = std::atan2(aside, ahead);
    const float bend = std::acos(std::clamp(wanted / std::max(std::hypot(ahead, aside), 1.0e-6f), -1.0f, 1.0f));

    const Quat more = turnAbout(hinge, straight + bend);
    m_locals[limb.m_hinge].rotation =
        normalize(conjugate(parentTurn(limb.m_hinge)) * more * m_globals[limb.m_hinge].rotation);
    const Quat swing = turnBetween(upper + rotate(more, lower), goal - from);
    m_locals[limb.m_from].rotation =
        normalize(conjugate(parentTurn(limb.m_from)) * swing * m_globals[limb.m_from].rotation);
    place(limb.m_from);
    m_locals[limb.m_end].rotation = normalize(conjugate(parentTurn(limb.m_end)) * endTurn);
    place(limb.m_end);
}

void Animator::lookAround() {
    const Quat chest = m_globals[m_named.m_chest].rotation;
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const auto turn = [&](std::size_t joint, float share) {
        const Quat parent = m_globals[static_cast<std::size_t>(parents[joint])].rotation;
        const Quat added = chest * facing(m_headTurn[0] * share, m_headTurn[1] * share) * conjugate(chest);
        m_locals[joint].rotation = normalize(conjugate(parent) * added * m_globals[joint].rotation);
        place(joint);
    };
    turn(m_named.m_neck, 0.42f);
    turn(m_named.m_head, 0.58f);
    for (const std::size_t eye : m_named.m_eye) {
        m_locals[eye].rotation = facing(m_eyeTurn[0], m_eyeTurn[1]);
        place(eye);
    }
}

void Animator::showFace() {
    const Expression& face = m_shown;
    const float size = m_eyes[0].m_radius / 0.0128f;
    const auto shift = [&](std::size_t joint, const Vec3& millimetres) {
        m_locals[joint].translation = m_locals[joint].translation + millimetres * (0.001f * size);
    };
    const float gaze = gazePitch();
    const float squint = std::clamp(RELAXED_LIDS + face.m_squint * 0.30f + face.m_smile * 0.14f, 0.0f, 0.5f);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const float sign = SIDE_SIGNS[side];
        const float whole = m_eyes[side].m_blinkAngle;
        const float follows = std::clamp(gaze, -0.4f, 0.3f);
        const float open = whole - follows * 0.55f;
        const float upper = -follows * 0.55f + open * (m_lids * UPPER_LID_SHARE + (1.0f - m_lids) * squint * 0.80f);
        const float lower =
            -follows * 0.22f - whole * (m_lids * (1.0f - UPPER_LID_SHARE) + (1.0f - m_lids) * squint * 0.35f);
        m_locals[m_named.m_lidUpper[side]].rotation = turnAbout(X_AXIS, upper);
        m_locals[m_named.m_lidLower[side]].rotation = turnAbout(X_AXIS, lower);
        shift(m_named.m_mouthCorner[side], Vec3{sign * 4.4f, 4.6f, -3.0f} * face.m_smile);
        shift(m_named.m_cheek[side], Vec3{sign * 1.2f, 3.2f, 1.6f} * face.m_smile);
        shift(
            m_named.m_browInner[side],
            Vec3{0.0f, 5.0f * face.m_browRaise, 0.0f} + Vec3{-sign * 1.8f, -2.6f, 0.6f} * face.m_browFurrow);
        shift(
            m_named.m_browOuter[side],
            Vec3{0.0f, 4.2f * face.m_browRaise, 0.0f} + Vec3{0.0f, -0.8f, 0.0f} * face.m_browFurrow);
    }
    m_locals[m_named.m_jaw].rotation = turnAbout(X_AXIS, std::lerp(LIPS_MEET, JAW_OPENS, face.m_jawOpen));
}

void Animator::place(std::size_t from) {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    for (std::size_t joint = from; joint < m_locals.size(); ++joint) {
        const Transform& local = m_locals[joint];
        m_globals[joint] =
            parents[joint] < 0 ? local : compose(m_globals[static_cast<std::size_t>(parents[joint])], local);
    }
}

std::size_t Animator::clip() const noexcept {
    return m_player->currentClip().value_or(0);
}

Junk::Animation::Animator& Animator::player() noexcept {
    return *m_player;
}

std::span<const Transform> Animator::locals() const noexcept {
    return m_locals;
}

std::span<const float> Animator::efforts() const noexcept {
    return m_efforts;
}

std::span<const Transform> Animator::globals() const noexcept {
    return m_globals;
}

float Animator::lidsClosed() const noexcept {
    return m_lids;
}

float Animator::gazePitch() const noexcept {
    return m_eyeTurn[1];
}

float Animator::mouthOpen() const noexcept {
    return m_shown.m_jawOpen;
}

float Animator::speed() const noexcept {
    return m_pose[m_library.rig().m_travel].translation.z * legLength(0);
}

}  // namespace MakersDozen::Creator
