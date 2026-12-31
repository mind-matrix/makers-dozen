#include "MakersDozen/Creator/Animator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "Easing.h"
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
/// How close to the hip a foot is raised at most, in leg lengths.
constexpr float SHORTEST_REACH = 0.5f;
/// How far under the hip, in leg lengths, an ankle is at the highest that is lifted onto something.
constexpr float HIGHEST_FOOT = 0.1f;
constexpr float TYPICAL_LEG = 0.80f;
/// From which share of the way on a hand or a foot touches its goal, and from how far a wrist is bent back on the hand
/// leans on the floor, in radians.
constexpr float TOUCHES = 0.9f;
constexpr float LEANS = 0.05f;
/// How high over the floor under the character a hand can be that reaches a floor, in metres.
constexpr float HANDS_NEAR_FLOOR = 0.6f;
/// How far wrists bend back on a floor, in radians, the steps in which that is looked for, and the seconds after which
/// half of it is left to go.
constexpr float WRIST_BENDS = 1.4f;
constexpr float WRIST_STEP = 0.05f;
constexpr float HANDS_REST = 0.04f;
/// How much a wrist that bends back raises the fingers, as a share of their length for each radian, from which on it
/// bends at all, and with which it bends as far as it has to.
constexpr float PALM_UP = -0.5f;
constexpr float PALM_DOWN = -0.1f;
/// How high over the floor, in leg lengths, a foot no longer pulls the hips down.
constexpr float OFF_THE_FLOOR = 0.04f;
/// How far an arm is stretched, as a share of its length, when the hips begin to go along with it.
constexpr float ARM_LEANS_AT = 0.97f;
/// Within how many metres before and after that they take up the way of the hand.
constexpr float ARM_LEANS_WITHIN = 0.02f;
/// How far the hips go along, in metres.
constexpr float FURTHEST_LEAN = 0.16f;
/// How much of the twist of a hand is in the bones of the forearm; the rest is in the wrist.
constexpr float TWIST_IN_FOREARM = 0.6f;
constexpr std::array<std::string_view, 5> BACK_JOINTS{"spine05", "spine04", "spine03", "spine02", "spine01"};
/// How far the back turns at most for what the hands aim at, in radians.
constexpr float MOST_AIM = 0.95f;
/// How near something can be that is still aimed at, in metres.
constexpr float NEAREST_AIM = 0.25f;
/// How often the back is turned to come closer to the goal, as what points at it does not turn about its own place.
constexpr int AIM_ATTEMPTS = 3;
/// How often a hand tries to get to its goal with an arm that bends only as arms do, and how near is near enough.
constexpr int ATTEMPTS_TO_REACH = 8;
constexpr float NEAR_ENOUGH = 3.0e-4f;
/// The angles by which an elbow may swivel out of the body, and between which one it does.
constexpr float FURTHEST_SWIVEL = 90.0f * DEGREE;
constexpr float SWIVEL_STEP = 10.0f * DEGREE;
/// How deep an arm is in the body, in metres, and how far its elbow has swivelled, and how far from where it was, that
/// are as unwelcome.
constexpr float UNWELCOME_DEPTH = 0.005f;
constexpr float UNWELCOME_SWIVEL = 30.0f * DEGREE;
constexpr float UNWELCOME_CHANGE = 45.0f * DEGREE;
/// In how many seconds an elbow comes most of the way to where it belongs.
constexpr float SWIVEL_SECONDS = 0.07f;
/// How often something is moved out of the body where it is deepest.
constexpr int WAYS_OUT = 4;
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
/// How many seconds ahead of the steered motion the arms look, and in how many steps, and within how many seconds about
/// half of the way to where they give way to is gone.
constexpr float ARMS_LOOK_AHEAD = 0.2f;
constexpr int LOOKS_AHEAD = 4;
constexpr float ARMS_HALF_LIFE = 0.06f;
/// How high over the floor, in leg lengths, a foot still stands.
constexpr float STANDS_UNDER = 0.004f;
/// Under how high over the floor, in leg lengths, a foot starts to lean as the floor does.
constexpr float LEANS_UNDER = 0.25f;
/// How far under the character the floor may be that a foot reaches down to, in leg lengths.
constexpr float DEEPEST_STEP = 0.55f;
/// How far over a foot the floor may be that it is lifted onto, in leg lengths.
constexpr float HIGHEST_STEP = 0.68f;
/// How many seconds ahead of a foot the floor counts that it swings towards.
constexpr float FOOT_LOOKS_AHEAD = 0.1f;
/// Under how high over the floor, in leg lengths, a foot looks for room for its toes, at how many places, and how high
/// the edge of a step is, in metres, that they would run into. Within how many seconds about half of the way there is
/// gone.
constexpr float LANDS_UNDER = 0.15f;
constexpr int PLACES_UNDER_TOES = 3;
constexpr float LOWEST_EDGE = 0.05f;
constexpr float ONTO_HALF_LIFE = 0.03f;
/// Within how many seconds about half is made up of how low the hips have to be, of a step up or down, and of how far a
/// foot in the air has to be raised over something.
constexpr float HIPS_HALF_LIFE = 0.06f;
constexpr float STEP_HALF_LIFE = 0.03f;
constexpr float RAISE_HALF_LIFE = 0.05f;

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

/// By how much `length` is more than none, taken up gently within `gently` on both sides of it.
float beyond(float length, float gently) {
    if (std::abs(length) >= gently) {
        return std::max(length, 0.0f);
    }
    return (length + gently) * (length + gently) / (4.0f * gently);
}

}  // namespace

Transform betweenPalms(const Vec3& left, const Vec3& right) {
    const Vec3 across = length(left - right) > 1.0e-4f ? normalize(left - right) : X_AXIS;
    const Vec3 ahead = normalize(cross(across, Y_AXIS));
    return {.translation = (left + right) * 0.5f, .rotation = turnOfAxes(across, cross(ahead, across), ahead)};
}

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
        named.m_forearm[side] = sided("lowerarm02");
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
    complete = complete && animator->takeClips();
    named.m_jaw = find("jaw");
    named.m_head = find("head");
    named.m_neck = find("neck02");
    named.m_chest = find("spine01");
    named.m_waist = find("spine03");
    for (const std::string_view joint : BACK_JOINTS) {
        named.m_back.push_back(find(joint));
    }
    animator->m_shown = animator->m_expression;
    animator->m_guard = LimbGuard::create(space);
    return complete && animator->m_guard != nullptr ? std::move(animator) : nullptr;
}

bool Animator::takeClips() {
    if (m_player != nullptr && m_player->clips().size() == m_library.clipCount()) {
        return true;
    }
    std::unique_ptr<Junk::Animation::Animator> player =
        Junk::Animation::Animator::create(m_library.clips(), nodeCount(m_library.rig().m_nodes));
    const std::optional<LayerId> over =
        player == nullptr ? std::nullopt
                          : player->addLayer({.m_weight = m_overShown > 0.0f ? ease(m_overShown) : 0.0f});
    if (!over.has_value()) {
        JUNK_LOG_ERROR(TAG, "takeClipsFailed: reason=player");
        return false;
    }
    std::vector<std::pair<LayerId, ActiveClip>> playing;
    if (m_player == nullptr) {
        playing.emplace_back(BASE_LAYER, ActiveClip{});
    } else {
        for (const auto& [before, now] : {std::pair{BASE_LAYER, BASE_LAYER}, std::pair{m_over, *over}}) {
            if (const std::optional<ActiveClip> active = m_player->activeClips(before)[0]; active.has_value()) {
                playing.emplace_back(now, *active);
            }
        }
    }
    std::ranges::sort(playing, std::ranges::greater{}, [](const auto& entry) { return entry.second.m_time; });
    for (std::size_t index = 0; index < playing.size(); ++index) {
        const auto& [layer, active] = playing[index];
        player->play(layer, active.m_clip, {.m_loop = active.m_loop});
        player->update(active.m_time - (index + 1 < playing.size() ? playing[index + 1].second.m_time : 0.0f));
    }
    m_player = std::move(player);
    m_over = *over;
    m_yields.resize(m_library.clipCount() * 2);
    return true;
}

void Animator::heedEvents() {
    for (const Junk::Animation::FiredEvent& fired : m_player->firedEvents()) {
        if (fired.m_event->m_name == "look") {
            m_looksAround = fired.m_event->m_payload != "ahead";
        }
    }
}

void Animator::setBody(const BodyShape& body, const Soles& soles, std::span<const WornCloth> clothes) {
    m_rest = body.m_joints;
    m_height = body.m_height;
    m_soles = soles;
    m_ground = soles.ground();
    m_eyes = body.m_eyes;
    m_guard->measure(body, clothes);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const auto& fingers = m_named.m_fingers[side];
        const auto restOf = [&](std::size_t finger, std::size_t joint) { return m_rest[fingers[finger][joint]]; };
        const Vec3 across = normalize(restOf(LimbGuard::FINGERS - 1, 0) - restOf(1, 0));
        const Vec3 curls = cross(restOf(2, 1) - restOf(2, 0), restOf(2, 2) - restOf(2, 1));
        m_bendsBack[side] = dot(curls, across) > 0.0f ? -across : across;
    }
    m_isNewBody = m_hasBody;
    m_hasBody = true;
    m_yields.assign(m_library.clipCount() * 2, {});
    m_momentYields.clear();
}

void Animator::makeRoomFor(const WornCloth& hanging) {
    m_guard->add(hanging);
    m_yields.assign(m_library.clipCount() * 2, {});
    m_momentYields.clear();
    m_yieldsBefore = m_shownYields;
    m_roomMade = 0.0f;
}

void Animator::play(std::size_t clip, bool loops) {
    static_cast<void>(takeClips());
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

void Animator::playOver(std::size_t clip, bool loops, std::optional<std::size_t> next) {
    static_cast<void>(takeClips());
    const auto index = static_cast<std::uint32_t>(clip);
    m_performedOver = loops ? std::nullopt : std::optional(clip);
    m_nextOver = loops ? std::nullopt : next;
    if (loops && m_isOver && clipOver() == clip) {
        return;
    }
    if (m_overShown > 0.0f) {
        m_player->crossFade(m_over, index, FADE_SECONDS, {.m_loop = loops, .m_fadeCurve = FadeCurve::SMOOTH});
    } else {
        m_player->play(m_over, index, {.m_loop = loops});
    }
    m_isOver = true;
}

void Animator::stopOver() {
    m_isOver = false;
    m_performedOver.reset();
    m_nextOver.reset();
}

std::optional<std::size_t> Animator::clipOver() const noexcept {
    return m_isOver ? m_player->currentClip(m_over) : std::nullopt;
}

void Animator::setHands(std::span<const HandTask> tasks, const std::array<Transform, 2>& palms) {
    m_tasks.assign(tasks.begin(), tasks.end());
    m_palms = palms;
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

bool Animator::isPaused() const noexcept {
    return m_paused;
}

void Animator::setLooksAround(bool looks) noexcept {
    m_looksAround = looks;
}

void Animator::steer(const SteeredMotionInterface& motion, const FloorInterface& floor) {
    m_steered = &motion;
    m_floor = &floor;
    m_footings = {};
    m_restedHands = {};
    m_hipsDrop = 0.0f;
    m_hipsLag = {};
    m_momentYields.clear();
    m_steeredYields = m_shownYields;
    m_player->stop(BASE_LAYER);
}

void Animator::stopSteering() {
    m_steered = nullptr;
    m_floor = nullptr;
    m_player->play(BASE_LAYER, static_cast<std::uint32_t>(m_restingClip), {.m_loop = true});
}

void Animator::setPlace(const CharacterPlace& place) noexcept {
    m_place = place;
}

const CharacterPlace& Animator::place() const noexcept {
    return m_place;
}

float Animator::legLength() const {
    return legLength(0);
}

float Animator::legScale() const {
    return legLength(0) / TYPICAL_LEG;
}

void Animator::advance(float seconds) {
    const float passed = m_paused ? 0.0f : seconds;
    m_step = passed;
    m_clock += passed;
    advanceClips(passed);
    advanceBlink(passed);
    advanceGaze(seconds);
    strike(1.0f, m_steered != nullptr);
    clearArms();
    noteHands();
    aimBody();
    useHands();
    restHandsOnFloor();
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

void Animator::strike(float breath, bool isInWorld) {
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
    plantFeet(isInWorld);
    joinPalms();
}

void Animator::advanceClips(float seconds) {
    if (m_isOver || m_overShown > 0.0f) {
        const float step = seconds / FADE_SECONDS;
        m_overShown = std::clamp(m_overShown + (m_isOver ? step : -step), 0.0f, 1.0f);
        m_player->setLayerWeight(m_over, ease(m_overShown));
        if (!m_isOver && m_overShown == 0.0f) {
            m_player->stop(m_over);
        }
    }
    m_player->update(seconds);
    if (seconds > 0.0f) {
        heedEvents();
    }
    const std::optional<ActiveClip> over = m_player->activeClips(m_over)[0];
    if (m_performedOver.has_value() && over.has_value() && over->m_clip == *m_performedOver &&
        over->m_time > m_library.duration(*m_performedOver) - FADE_SECONDS) {
        if (m_nextOver.has_value()) {
            playOver(*m_nextOver, true);
        } else {
            stopOver();
        }
    }
    const std::optional<ActiveClip> active = m_player->activeClips(BASE_LAYER)[0];
    if (m_performed.has_value() && active.has_value() && active->m_clip == *m_performed &&
        active->m_time > m_library.duration(*m_performed) - FADE_SECONDS) {
        play(m_restingClip, true);
    }
    if (!std::exchange(m_isNewBody, false)) {
        m_roomMade = std::min(m_roomMade + seconds / FADE_SECONDS, 1.0f);
        m_shownYields = blended(m_yieldsBefore, yieldsNow(seconds), ease(m_roomMade));
    }
    const MotionRig& rig = m_library.rig();
    m_pose.assign(nodeCount(rig.m_nodes), Transform{});
    if (m_steered != nullptr) {
        m_steered->sample(m_pose);
    }
    m_player->sample(m_pose);
    m_efforts.resize(rig.m_muscleCount);
    for (std::size_t muscle = 0; muscle < m_efforts.size(); ++muscle) {
        m_efforts[muscle] = m_pose[rig.m_muscles + muscle].translation.x;
    }
}

const ArmYields& Animator::yieldsOfMoment(std::uint32_t moment) {
    const auto [known, isNew] = m_momentYields.try_emplace(moment);
    if (isNew) {
        m_pose.assign(nodeCount(m_library.rig().m_nodes), Transform{});
        m_steered->sampleMoment(moment, m_pose);
        strike(0.0f, false);
        const SwungBody body = swung();
        known->second = yieldsOf(*m_guard, {&body, 1}, 1.0f, false).front();
    }
    return known->second;
}

ArmYields Animator::yieldsSteered(float seconds) {
    ArmYields ahead{};
    for (int look = 0; look <= LOOKS_AHEAD; ++look) {
        const float away = ARMS_LOOK_AHEAD * static_cast<float>(look) / static_cast<float>(LOOKS_AHEAD);
        ahead = blended(ahead, yieldsOfMoment(m_steered->momentIn(away)), 1.0f / static_cast<float>(look + 1));
    }
    m_steeredYields = blended(ahead, m_steeredYields, std::exp2(-seconds / ARMS_HALF_LIFE));
    return m_steeredYields;
}

ArmYields Animator::yieldsNow(float seconds) {
    ArmYields shown = m_steered != nullptr ? yieldsSteered(seconds) : ArmYields{};
    for (std::uint32_t index = 0; index < m_player->layerCount(); ++index) {
        const LayerId layer{index};
        const auto active = m_player->activeClips(layer);
        const std::optional<LayerOptions> options = m_player->layerOptions(layer);
        if (!active[0].has_value() || !options.has_value() || options->m_blend == LayerBlend::ADDITIVE) {
            continue;
        }
        ArmYields own{};
        float counted = 0.0f;
        for (const std::optional<ActiveClip>& clip : active) {
            if (clip.has_value() && clip->m_share > 0.0f) {
                counted += clip->m_share;
                own = blended(own, yieldsOfClip(*clip), clip->m_share / counted);
            }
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
    if (m_looksAround && !m_globals.empty() && m_globals[m_named.m_chest].rotation != Quat{0.0f, 0.0f, 0.0f, 0.0f}) {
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

void Animator::lowerHips(const std::array<Vec3, 2>& goals, const std::array<float, 2>& shares) {
    float drop = 0.0f;
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Reach& leg = m_named.m_legs[side];
        const Vec3 hip = m_globals[leg.m_from].translation;
        const Vec3 way = goals[side] - hip;
        const float longest = LONGEST_REACH * (length(m_rest[leg.m_hinge] - m_rest[leg.m_from]) +
                                               length(m_rest[leg.m_end] - m_rest[leg.m_hinge]));
        const float below = std::sqrt(std::max(longest * longest - way.x * way.x - way.z * way.z, 0.0f));
        const float stands = 1.0f - ease(m_pose[m_library.rig().m_ankles[side]].translation.y / OFF_THE_FLOOR);
        drop = std::max(drop, (-way.y - below) * stands * shares[side]);
    }
    if (m_steered != nullptr && m_step > 0.0f) {
        m_hipsLag.m_amount.y = m_hipsDrop - drop;
        m_hipsLag.settle(HIPS_HALF_LIFE, m_step);
        drop += m_hipsLag.m_amount.y;
    }
    m_hipsDrop = drop;
    m_locals[0].translation.y -= drop;
    place(0);
}

FloorSpot Animator::floorFor(std::size_t side, const Vec3& spot, float lift) const {
    const float height = m_place.m_position.y;
    const FloorSpot found = m_floor->under(spot);
    const bool isInReach = found.m_height > height - DEEPEST_STEP * legLength(side) &&
                           found.m_height < height + lift + HIGHEST_STEP * legLength(side);
    return isInReach ? found : FloorSpot{.m_height = height};
}

float Animator::distanceToEdge(std::size_t side, const Vec3& toes, const Vec3& way, float lift) const {
    float reach = 0.0f;
    for (const Vec3& point : m_soles.m_points[side]) {
        reach = std::max(reach, point.z - m_rest[m_named.m_toes[side]].z);
    }
    const float height = floorFor(side, toes, lift).m_height;
    for (int place = 1; place <= PLACES_UNDER_TOES; ++place) {
        const float away = reach * static_cast<float>(place) / static_cast<float>(PLACES_UNDER_TOES);
        if (floorFor(side, toes + way * away, lift).m_height > height + LOWEST_EDGE) {
            return away;
        }
    }
    return 0.0f;
}

Vec3 Animator::footingOf(std::size_t side, const Vec3& goal, float lift) {
    Footing& footing = m_footings[side];
    const std::size_t ankle = m_named.m_legs[side].m_end;
    const Quat heading = turnAbout(Y_AXIS, m_place.m_heading);
    const Vec3 ball = goal + rotate(m_globals[ankle].rotation, m_rest[m_named.m_toes[side]] - m_rest[ankle]);
    const Vec3 inMotion = m_place.m_position + rotate(heading, ball);
    const float follows = m_steered->footing();
    const bool stands = lift < STANDS_UNDER * legLength(side) && follows > 0.5f;
    const Vec3 inMotionOnFloor{inMotion.x, m_place.m_position.y, inMotion.z};
    const Vec3 pointsTo = rotate(heading * m_globals[ankle].rotation, Z_AXIS);
    const Vec3 way = normalize(Vec3{pointsTo.x, 0.0f, pointsTo.z});
    const float lands = std::max(1.0f - lift / (LANDS_UNDER * legLength(side)), 0.0f);
    const Vec3 held = footing.m_lock.follow(inMotionOnFloor, stands, m_step);
    const Vec3 onto = lands > 0.0f ? way * (lands * distanceToEdge(side, held, way, lift)) : Vec3{};
    footing.m_ontoLag.m_amount = footing.m_onto - onto;
    footing.m_ontoLag.settle(ONTO_HALF_LIFE, m_step);
    footing.m_onto = onto + footing.m_ontoLag.m_amount;
    const Vec3 toes = held + footing.m_onto;
    FloorSpot floor = floorFor(side, toes, lift);
    if (footing.m_floor.has_value() && m_step > 0.0f) {
        if (!stands) {
            const Vec3 speed = (toes - footing.m_toes) * (1.0f / m_step);
            floor.m_height = std::max(floor.m_height, floorFor(side, toes + speed * FOOT_LOOKS_AHEAD, lift).m_height);
        }
        footing.m_floorLag.m_amount.y = footing.m_floor->m_height - floor.m_height;
        footing.m_floorLag.settle(STEP_HALF_LIFE, m_step);
        floor.m_height += footing.m_floorLag.m_amount.y;
        const float left = std::exp2(-m_step / STEP_HALF_LIFE);
        floor.m_normal = normalize(lerp(floor.m_normal, footing.m_floor->m_normal, left));
    }
    footing.m_toes = toes;
    footing.m_floor = floor;

    const Quat back = conjugate(heading);
    const Vec3 onFloor{ball.x, m_ground, ball.z};
    const float leans = follows * std::max(1.0f - lift / (LEANS_UNDER * legLength(side)), 0.0f);
    const Quat lean = slerp(Quat{}, turnBetween(Y_AXIS, rotate(back, floor.m_normal)), leans);
    const auto parent = static_cast<std::size_t>(m_space.jointParents()[ankle]);
    m_locals[ankle].rotation = normalize(conjugate(m_globals[parent].rotation) * lean * m_globals[ankle].rotation);
    place(ankle);

    const Vec3 moved = rotate(back, Vec3{toes.x - inMotion.x, 0.0f, toes.z - inMotion.z});
    const float under = floor.m_height - m_place.m_position.y;
    const float raised = std::max(under - lift, 0.0f);
    footing.m_raised.m_amount.y = footing.m_raise - raised;
    footing.m_raised.settle(RAISE_HALF_LIFE, m_step);
    footing.m_raise = raised + footing.m_raised.m_amount.y;
    Vec3 stood = onFloor + rotate(lean, goal - onFloor) + moved + Y_AXIS * std::lerp(footing.m_raise, under, follows);
    const Vec3 hip = m_globals[m_named.m_legs[side].m_from].translation;
    const float shortest = SHORTEST_REACH * legLength(side);
    const float below =
        shortest * shortest - (stood.x - hip.x) * (stood.x - hip.x) - (stood.z - hip.z) * (stood.z - hip.z);
    const float highest = hip.y - std::max(std::sqrt(std::max(below, 0.0f)), HIGHEST_FOOT * legLength(side));
    stood.y = std::min(stood.y, std::max(highest, goal.y));
    return stood;
}

Transform Animator::seenFromPlace(const Transform& inWorld) const {
    const Quat back = conjugate(turnAbout(Y_AXIS, m_place.m_heading));
    return {
        .translation = rotate(back, inWorld.translation - m_place.m_position) + Y_AXIS * m_ground,
        .rotation = normalize(back * inWorld.rotation)};
}

Vec3 Animator::standOn(std::size_t side, const SteeredFoot& foot, const Vec3& goal) {
    const std::size_t ankle = m_named.m_legs[side].m_end;
    const Transform ball = seenFromPlace(foot.m_ball);
    const auto parent = static_cast<std::size_t>(m_space.jointParents()[ankle]);
    const Quat turn = slerp(m_globals[ankle].rotation, ball.rotation, foot.m_share);
    m_locals[ankle].rotation = normalize(conjugate(m_globals[parent].rotation) * turn);
    place(ankle);
    float sole = m_ground;
    for (const Vec3& point : m_soles.m_points[side]) {
        sole = std::min(sole, point.y);
    }
    const Vec3& toes = m_rest[m_named.m_toes[side]];
    const Vec3 standing = ball.translation + rotate(ball.rotation, m_rest[ankle] - Vec3{toes.x, sole, toes.z});
    return lerp(goal, standing, foot.m_share);
}

void Animator::plantFeet(bool isInWorld) {
    std::array<Vec3, 2> goals{};
    const std::array<SteeredFoot, 2> feet = isInWorld ? m_steered->feet() : std::array<SteeredFoot, 2>{};
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Vec3 hip = m_rest[m_named.m_legs[side].m_from];
        const Vec3 planted = m_pose[m_library.rig().m_ankles[side]].translation * legLength(side);
        goals[side] = {hip.x + planted.x, m_ground + planted.y - lowestUnder(side), hip.z + planted.z};
        if (isInWorld && feet[side].m_share < 1.0f) {
            goals[side] = footingOf(side, goals[side], planted.y);
        }
        if (feet[side].m_share > 0.0f) {
            goals[side] = standOn(side, feet[side], goals[side]);
        }
    }
    lowerHips(goals, {1.0f - feet[0].m_share, 1.0f - feet[1].m_share});
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        reach(m_named.m_legs[side], goals[side]);
    }
    m_footGoals = goals;
}

void Animator::noteHands() {
    std::array<Vec3, 2> palms{};
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        m_wristsInClips[side] = m_globals[m_named.m_arms[side].m_end];
        palms[side] = transformPoint(m_wristsInClips[side], m_palms[side].translation);
    }
    m_betweenHands = betweenPalms(palms[0], palms[1]);
}

Transform Animator::placeOf(const FollowingPlace& place) const {
    switch (place.m_base) {
        case FollowingPlace::Base::CHARACTER:
            return place.m_place;
        case FollowingPlace::Base::JOINT:
            return compose(m_globals[place.m_joint], place.m_place);
        case FollowingPlace::Base::LEFT_HAND:
            return compose(m_wristsInClips[0], place.m_place);
        case FollowingPlace::Base::RIGHT_HAND:
            return compose(m_wristsInClips[1], place.m_place);
        case FollowingPlace::Base::BOTH_HANDS:
            break;
    }
    return compose(m_betweenHands, place.m_place);
}

Transform Animator::goalOf(const HandTask& task) const {
    const Transform held =
        task.m_gone >= 1.0f ? placeOf(task.m_to) : between(placeOf(task.m_from), placeOf(task.m_to), task.m_gone);
    return compose(held, task.m_wrist);
}

float Animator::handFreedom(std::size_t side) const {
    return m_pose.empty() ? 0.0f : std::clamp(m_pose[m_library.rig().m_hands[side]].translation.x, 0.0f, 1.0f);
}

Vec3 Animator::wayOut(std::span<const Vec3> places) const {
    Vec3 way{};
    for (int pass = 0; pass < WAYS_OUT; ++pass) {
        Vec3 deepest{};
        for (const Vec3& place : places) {
            const Vec3 out = m_guard->wayOut(m_globals, {.m_centre = place + way, .m_ignoresHanging = true});
            deepest = dot(out, out) > dot(deepest, deepest) ? out : deepest;
        }
        way = way + deepest;
    }
    return way;
}

void Animator::gatherReaching() {
    m_reaching = m_tasks;
    if (m_steered == nullptr) {
        return;
    }
    const std::array<SteeredHand, 2> hands = m_steered->hands();
    for (std::size_t side = 0; side < hands.size(); ++side) {
        const SteeredHand& hand = hands[side];
        if (hand.m_share > 0.0f || hand.m_grasp > 0.0f) {
            m_reaching.push_back(
                {.m_hand = static_cast<Hand>(side),
                 .m_reach = hand.m_share,
                 .m_to = {.m_place = seenFromPlace(hand.m_wrist)},
                 .m_grasp = hand.m_grasp,
                 .m_fingers = hand.m_fingers});
        }
    }
}

void Animator::leanTowardsGoals() {
    Vec3 lean{};
    for (const HandTask& task : m_tasks) {
        const Reach& arm = m_named.m_arms[static_cast<std::size_t>(task.m_hand)];
        const Vec3 way = goalOf(task).translation - m_globals[arm.m_from].translation;
        const float longest = ARM_LEANS_AT * (length(m_rest[arm.m_hinge] - m_rest[arm.m_from]) +
                                              length(m_rest[arm.m_end] - m_rest[arm.m_hinge]));
        const float missing = beyond(length(way) - longest, ARM_LEANS_WITHIN);
        lean = lean + way * (missing * task.m_reach / std::max(length(way), 1.0e-6f));
    }
    const float far = length(lean);
    if (far < 1.0e-5f) {
        return;
    }
    m_locals[0].translation = m_locals[0].translation + lean * (std::min(far, FURTHEST_LEAN) / far);
    place(0);
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        reach(m_named.m_legs[side], m_footGoals[side]);
    }
}

void Animator::useHands() {
    gatherReaching();
    leanTowardsGoals();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        if (std::ranges::none_of(m_reaching, [&](const HandTask& task) {
                return static_cast<std::size_t>(task.m_hand) == side && task.m_reach > 0.0f;
            })) {
            m_reached[side] = {};
        }
    }
    for (const HandTask& task : m_reaching) {
        const auto side = static_cast<std::size_t>(task.m_hand);
        if (task.m_reach > 0.0f) {
            Transform goal = goalOf(task);
            goal.translation = goal.translation + task.m_aside;
            bringHand(side, goal, task.m_reach);
        }
        for (std::size_t joint = 0; joint < task.m_fingers.size(); ++joint) {
            const std::size_t at = m_named.m_fingers[side][joint / FINGER_JOINTS][joint % FINGER_JOINTS];
            m_locals[at].rotation = slerp(m_locals[at].rotation, task.m_fingers[joint], task.m_grasp);
        }
        place(m_named.m_arms[side].m_end);
    }
}

void Animator::restHandsOnFloor() {
    if (m_steered == nullptr) {
        return;
    }
    const std::array<FingerEnd, LimbGuard::FINGERS>& ends = m_guard->fingerEnds();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Reach& arm = m_named.m_arms[side];
        const Vec3 wrist = m_globals[arm.m_end].translation;
        if (wrist.y - m_ground > HANDS_NEAR_FLOOR) {
            m_restedHands[side] = 0.0f;
            continue;
        }
        const Vec3 under = m_place.m_position + rotate(turnAbout(Y_AXIS, m_place.m_heading), {wrist.x, 0.0f, wrist.z});
        const float floor = m_floor->under(under).m_height - m_place.m_position.y + m_ground;
        const auto lowestFinger = [&] {
            Vec3 lowest{0.0f, std::numeric_limits<float>::max(), 0.0f};
            for (std::size_t finger = 0; finger < ends.size(); ++finger) {
                Vec3 tip = ends[finger].m_tip;
                tip.x *= SIDE_SIGNS[side];
                tip = transformPoint(m_globals[m_named.m_fingers[side][finger].back()], tip);
                tip.y -= ends[finger].m_radius;
                lowest = tip.y < lowest.y ? tip : lowest;
            }
            return lowest;
        };
        const Quat hand = m_globals[arm.m_end].rotation;
        const Vec3 fingers = normalize(lowestFinger() - wrist);
        const Vec3 back = rotate(hand, m_bendsBack[side]);
        const float raises = cross(back, fingers).y;
        const float far = length(lowestFinger() - wrist);
        const float wanted = std::min((floor - wrist.y) / far, 0.0f);
        float bend = 0.0f;
        for (float more = WRIST_STEP; fingers.y < wanted && more <= WRIST_BENDS; more += WRIST_STEP) {
            bend = more;
            if (fingers.y * std::cos(more) + raises * std::sin(more) >= wanted) {
                break;
            }
        }
        bend *= smoothstep(PALM_UP, PALM_DOWN, raises);
        float& bent = m_restedHands[side];
        bent = bend + (bent - bend) * std::exp2(-m_step / HANDS_REST);
        if (bent > 1.0e-3f) {
            const auto forearm = static_cast<std::size_t>(m_space.jointParents()[arm.m_end]);
            m_locals[arm.m_end].rotation =
                normalize(conjugate(m_globals[forearm].rotation) * turnAbout(back, bent) * hand);
            m_library.limits().hold(arm.m_end, m_locals[arm.m_end].rotation);
            place(arm.m_end);
        }
        const float lowest = std::min(lowestFinger().y, wrist.y - m_guard->girth().m_wrist);
        if (lowest < floor) {
            reach(arm, wrist + Y_AXIS * (floor - lowest));
        }
    }
}

void Animator::bringHand(std::size_t side, const Transform& goal, float share) {
    const Reach& arm = m_named.m_arms[side];
    const std::array<std::size_t, 4> joints{arm.m_from, arm.m_hinge, m_named.m_forearm[side], arm.m_end};
    ReachedArm& reached = m_reached[side];
    if (share != reached.m_share) {
        reached.m_isLeaving = share < reached.m_share;
        reached.m_share = share;
    }
    std::array<Quat, 4> inClip{};
    std::ranges::transform(joints, inClip.begin(), [this](std::size_t joint) { return m_locals[joint].rotation; });
    if (!reached.m_isLeaving) {
        reachWith(side, goal);
        std::ranges::transform(
            joints, reached.m_turns.begin(), [this](std::size_t joint) { return m_locals[joint].rotation; });
    }
    for (std::size_t index = 0; index < joints.size(); ++index) {
        m_locals[joints[index]].rotation = slerp(inClip[index], reached.m_turns[index], share);
    }
    place(arm.m_from);
}

void Animator::reachWith(std::size_t side, const Transform& goal) {
    const Reach& arm = m_named.m_arms[side];
    const auto forearm = static_cast<std::size_t>(m_space.jointParents()[arm.m_end]);
    const Vec3 palm = m_palms[side].translation;
    const Vec3 palmGoal = transformPoint(goal, palm);
    Vec3 wristGoal = goal.translation;
    for (int attempt = 0; attempt < ATTEMPTS_TO_REACH; ++attempt) {
        m_locals[arm.m_end].rotation = normalize(conjugate(m_globals[forearm].rotation) * goal.rotation);
        place(arm.m_end);
        reach(arm, wristGoal);
        if (attempt == 0) {
            swivel(side);
        }
        twistForearm(side);
        for (const std::size_t joint : {arm.m_from, arm.m_hinge, m_named.m_forearm[side], arm.m_end}) {
            m_library.limits().hold(joint, m_locals[joint].rotation);
        }
        place(arm.m_from);
        const Vec3 missed = palmGoal - transformPoint(m_globals[arm.m_end], palm);
        if (length(missed) < NEAR_ENOUGH) {
            return;
        }
        wristGoal = m_globals[arm.m_end].translation + missed;
    }
}

float Animator::swivelOut(std::size_t side) const {
    const Reach& arm = m_named.m_arms[side];
    const Vec3 shoulder = m_globals[arm.m_from].translation;
    const Vec3 elbow = m_globals[arm.m_hinge].translation - shoulder;
    const Vec3 wrist = m_globals[arm.m_end].translation - shoulder;
    const Vec3 axis = normalize(wrist);
    const ArmGirth& girth = m_guard->girth();
    const auto unwelcome = [&](float swivel) {
        const Vec3 bent = rotate(turnAbout(axis, swivel), elbow);
        const auto depth = [&](const Vec3& place, float radius) {
            return length(
                m_guard->wayOut(m_globals, {.m_centre = shoulder + place, .m_radius = radius, .m_leansOnCloth = true}));
        };
        float deepest = std::max(depth(bent * 0.75f, girth.m_elbow), depth(bent, girth.m_elbow));
        for (const float share : {0.25f, 0.5f, 0.75f}) {
            deepest = std::max(deepest, depth(bent + (wrist - bent) * share, girth.m_forearm));
        }
        const float changed = swivel - m_reached[side].m_swivel.value_or(swivel);
        return std::pow(deepest / UNWELCOME_DEPTH, 2.0f) + std::pow(swivel / UNWELCOME_SWIVEL, 2.0f) +
               std::pow(changed / UNWELCOME_CHANGE, 2.0f);
    };
    float best = 0.0f;
    float least = unwelcome(best);
    for (float step = SWIVEL_STEP; step > SWIVEL_STEP / 8.0f; step *= 0.5f) {
        const float middle = best;
        const float furthest = step == SWIVEL_STEP ? FURTHEST_SWIVEL : step;
        for (float swivel = middle - furthest; swivel <= middle + furthest; swivel += step) {
            if (const float cost = unwelcome(swivel); cost < least) {
                least = cost;
                best = swivel;
            }
        }
    }
    return best;
}

void Animator::swivel(std::size_t side) {
    const Reach& arm = m_named.m_arms[side];
    std::optional<float>& swivel = m_reached[side].m_swivel;
    const float wanted = swivelOut(side);
    const float before = swivel.value_or(wanted);
    swivel = wanted + (before - wanted) * std::exp(-m_step / SWIVEL_SECONDS);
    const Vec3 way = m_globals[arm.m_end].translation - m_globals[arm.m_from].translation;
    const Quat about = turnAbout(normalize(way), *swivel);
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const auto keep = [&](std::size_t joint, const Quat& turn) {
        const Quat parent = m_globals[static_cast<std::size_t>(parents[joint])].rotation;
        m_locals[joint].rotation = normalize(conjugate(parent) * turn);
        place(joint);
    };
    const Quat hand = m_globals[arm.m_end].rotation;
    keep(arm.m_from, about * m_globals[arm.m_from].rotation);
    keep(arm.m_end, hand);
}

void Animator::twistForearm(std::size_t side) {
    const Reach& arm = m_named.m_arms[side];
    const std::size_t forearm = m_named.m_forearm[side];
    const Vec3 bone = normalize(m_rest[arm.m_end] - m_rest[arm.m_hinge]);
    const Quat hand = m_globals[arm.m_end].rotation;
    const float before = twistAbout(bone, m_locals[forearm].rotation) / TWIST_IN_FOREARM;
    const float wanted = twistAbout(bone, conjugate(m_globals[arm.m_hinge].rotation) * hand);
    const float twist = before + std::remainder(wanted - before, 2.0f * PI);
    m_locals[forearm].rotation = turnAbout(bone, twist * TWIST_IN_FOREARM);
    place(forearm);
    const Quat parent = m_globals[static_cast<std::size_t>(m_space.jointParents()[arm.m_end])].rotation;
    m_locals[arm.m_end].rotation = normalize(conjugate(parent) * hand);
    place(arm.m_end);
}

void Animator::joinPalms() {
    const Vec3 palmsHeld = m_pose[m_library.rig().m_palms].translation;
    if (palmsHeld.y <= 0.0f) {
        return;
    }
    const Transform chest = m_globals[m_named.m_chest];
    const float size = legScale();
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
            strike(0.0f, false);
            moments.push_back(swung());
        }
        yields = yieldsOf(*m_guard, moments, apart(clip, loops), loops);
    }
    return yieldsAt(yields, active.m_time / apart(clip, loops), loops);
}

void Animator::setAim(const Aim& aim) noexcept {
    m_aim = aim;
}

void Animator::turnBack(const Quat& turn) {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    Quat below = m_globals[static_cast<std::size_t>(parents[m_named.m_back.front()])].rotation;
    float share = 0.0f;
    for (const std::size_t joint : m_named.m_back) {
        share += 1.0f / static_cast<float>(m_named.m_back.size());
        const Quat turned = slerp(Quat{}, turn, share) * m_globals[joint].rotation;
        m_locals[joint].rotation = normalize(conjugate(below) * turned);
        below = turned;
    }
    place(m_named.m_back.front());
}

void Animator::aimBody() {
    if (m_aim.m_share <= 0.0f) {
        return;
    }
    for (int attempt = 0; attempt < AIM_ATTEMPTS; ++attempt) {
        const Transform from = placeOf(m_aim.m_from);
        const Vec3 way = m_aim.m_at - from.translation;
        if (length(way) < NEAREST_AIM) {
            return;
        }
        const Quat turn = turnBetween(rotate(from.rotation, Z_AXIS), normalize(way));
        const float angle = 2.0f * std::acos(std::clamp(std::abs(turn.w), 0.0f, 1.0f));
        const float share = attempt == 0 ? m_aim.m_share * std::min(MOST_AIM / std::max(angle, MOST_AIM), 1.0f) : 1.0f;
        turnBack(slerp(Quat{}, turn, share));
        noteHands();
        if (m_aim.m_share < 1.0f || angle > MOST_AIM) {
            return;
        }
    }
}

void Animator::clearArms() {
    const std::span<const std::int16_t> parents = m_space.jointParents();
    const auto turn = [&](std::size_t joint, const Quat& by) {
        const Quat parent = m_globals[static_cast<std::size_t>(parents[joint])].rotation;
        m_locals[joint].rotation = normalize(conjugate(parent) * by * m_globals[joint].rotation);
    };
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const float share = 1.0f - handFreedom(side);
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

const std::array<Transform, 2>& Animator::wristsInClips() const noexcept {
    return m_wristsInClips;
}

const Transform& Animator::betweenHands() const noexcept {
    return m_betweenHands;
}

std::span<const FingerEnd> Animator::fingerEnds() const noexcept {
    return m_guard->fingerEnds();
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

Contacts Animator::contacts() const {
    Contacts contacts;
    if (m_steered == nullptr) {
        return contacts;
    }
    const std::array<SteeredFoot, 2> feet = m_steered->feet();
    const std::array<SteeredHand, 2> hands = m_steered->hands();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const std::size_t ankle = m_named.m_legs[side].m_end;
        if (feet[side].m_share > 0.0f ? feet[side].m_share > TOUCHES : m_footings[side].m_lock.isHeld()) {
            const Vec3& toes = m_rest[m_named.m_toes[side]];
            const Transform& foot = m_globals[ankle];
            const Vec3 ball = Vec3{toes.x, m_ground, toes.z} - m_rest[ankle];
            contacts.m_feet[side] = {
                .translation = foot.translation + rotate(foot.rotation, ball), .rotation = foot.rotation};
        }
        if (hands[side].m_share > TOUCHES || m_restedHands[side] > LEANS) {
            contacts.m_hands[side] = compose(m_globals[m_named.m_arms[side].m_end], m_palms[side]);
        }
    }
    return contacts;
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
