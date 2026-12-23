#include "MakersDozen/Creator/Animator.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Noise.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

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
        m_space(space), m_library(library), m_locals(space.jointCount()), m_globals(space.jointCount()) {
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
        named.m_thigh[side] = sided("upperleg01");
        named.m_knee[side] = sided("lowerleg01");
        named.m_ankle[side] = sided("foot");
        named.m_upperArm[side] = sided("upperarm01");
        named.m_clavicle[side] = sided("clavicle");
        named.m_eye[side] = sided("eye");
        named.m_lidUpper[side] = sided("lidUpper");
        named.m_lidLower[side] = sided("lidLower");
        named.m_mouthCorner[side] = sided("mouthCorner");
        named.m_cheek[side] = sided("cheek");
        named.m_browInner[side] = sided("browInner");
        named.m_browOuter[side] = sided("browOuter");
    }
    named.m_jaw = find("jaw");
    named.m_head = find("head");
    named.m_neck = find("neck02");
    named.m_chest = find("spine01");
    named.m_waist = find("spine03");
    animator->m_shown = animator->m_expression;
    return complete ? std::move(animator) : nullptr;
}

void Animator::setBody(const BodyShape& body, float armSpread) {
    m_rest = body.m_joints;
    m_eyes = body.m_eyes;
    m_armSpread = armSpread;
}

void Animator::play(std::size_t clip, bool loops) {
    if (loops) {
        m_restingClip = clip;
    }
    if (clip == m_clip && loops && m_loops) {
        return;
    }
    m_previousClip = m_clip;
    m_previousTime = m_clipTime;
    m_previousLoops = m_loops;
    m_clip = clip;
    m_clipTime = 0.0f;
    m_loops = loops;
    m_fade = 0.0f;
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
    const std::span<const std::int16_t> parents = m_space.jointParents();
    for (std::size_t joint = 0; joint < m_locals.size(); ++joint) {
        const Vec3 offset =
            parents[joint] < 0 ? m_rest[joint] : m_rest[joint] - m_rest[static_cast<std::size_t>(parents[joint])];
        m_locals[joint] = Transform{.translation = offset};
    }
    const std::span<const std::uint16_t> driven = m_library.joints();
    for (std::size_t index = 0; index < driven.size(); ++index) {
        m_locals[driven[index]].rotation = m_sample.m_turns[index];
    }
    const float legs = m_rest[m_named.m_thigh[0]].y - m_rest[m_named.m_ankle[0]].y;
    m_locals[0].translation = m_rest[0] + m_sample.m_pelvis * legs;
    breathe();
    showFace();
    place(0);
    plantFeet();
    lookAround();
}

void Animator::advanceClips(float seconds) {
    m_clipTime += seconds;
    m_previousTime += seconds;
    m_fade = std::min(m_fade + seconds / FADE_SECONDS, 1.0f);
    if (!m_loops && m_clipTime > m_library.duration(m_clip) - FADE_SECONDS) {
        play(m_restingClip, true);
    }
    m_library.sample(m_clip, m_clipTime, m_loops, m_sample);
    if (m_fade < 1.0f) {
        m_library.sample(m_previousClip, m_previousTime, m_previousLoops, m_previousSample);
        blend(m_sample, m_previousSample, 1.0f - ease(m_fade));
    }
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

void Animator::breathe() {
    const float breath = std::sin(m_clock / BREATH_SECONDS * 2.0f * PI);
    const float sway = std::sin(m_clock * 0.47f) * 0.6f + std::sin(m_clock * 0.31f + 1.3f) * 0.4f;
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
        const std::size_t arm = m_named.m_upperArm[side];
        m_locals[arm].rotation = turnAbout(Z_AXIS, m_armSpread * SIDE_SIGNS[side]) * m_locals[arm].rotation;
    }
}

void Animator::plantFeet() {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const std::size_t thigh = m_named.m_thigh[side];
        const std::size_t knee = m_named.m_knee[side];
        const std::size_t ankle = m_named.m_ankle[side];
        const Quat footTurn = m_globals[ankle].rotation;
        const float legs = m_rest[thigh].y - m_rest[ankle].y;
        const Vec3 hip = m_globals[thigh].translation;
        const Vec3 planted = m_sample.m_ankles[side];
        const Vec3 goal{hip.x + planted.x * legs, m_rest[ankle].y + planted.y * legs, hip.z + planted.z * legs};

        const Vec3 upper = m_globals[knee].translation - hip;
        const Vec3 lower = m_globals[ankle].translation - m_globals[knee].translation;
        const float upperLength = length(upper);
        const float lowerLength = length(lower);
        const float reach = std::min(length(goal - hip), (upperLength + lowerLength) * LONGEST_REACH);
        const float cosine = (reach * reach - upperLength * upperLength - lowerLength * lowerLength) /
                             (2.0f * upperLength * lowerLength);
        const float bend = std::acos(std::clamp(cosine, -1.0f, 1.0f));
        const float bent = std::acos(std::clamp(dot(upper, lower) / (upperLength * lowerLength), -1.0f, 1.0f));
        Vec3 hinge = cross(upper, lower);
        hinge = dot(hinge, hinge) > 1.0e-8f ? normalize(hinge) : X_AXIS;

        const Quat kneeParent = m_globals[static_cast<std::size_t>(parents[knee])].rotation;
        m_locals[knee].rotation =
            normalize(conjugate(kneeParent) * turnAbout(hinge, bend - bent) * m_globals[knee].rotation);
        const Vec3 reached = upper + rotate(turnAbout(hinge, bend - bent), lower);
        const Quat thighParent = m_globals[static_cast<std::size_t>(parents[thigh])].rotation;
        m_locals[thigh].rotation =
            normalize(conjugate(thighParent) * turnBetween(reached, goal - hip) * m_globals[thigh].rotation);
        place(thigh);
        const Quat ankleParent = m_globals[static_cast<std::size_t>(parents[ankle])].rotation;
        m_locals[ankle].rotation = normalize(conjugate(ankleParent) * footTurn);
        place(ankle);
    }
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
    m_locals[m_named.m_jaw].rotation = turnAbout(X_AXIS, face.m_jawOpen * 11.0f * DEGREE);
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
    return m_clip;
}

std::span<const Transform> Animator::locals() const noexcept {
    return m_locals;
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

}  // namespace MakersDozen::Creator
