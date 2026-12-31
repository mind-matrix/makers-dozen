#include "MakersDozen/Tumbling/Tumbler.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Tumbling {

namespace {

using Creator::CharacterPlace;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Tumbler";

constexpr std::array<std::string_view, 2> SIDES{".L", ".R"};
constexpr std::array<BodyPart, 2> FEET{BodyPart::LEFT_FOOT, BodyPart::RIGHT_FOOT};

/// How hard the muscles work at first and in the end, as a share of what they can, how long they do, and how long it
/// takes the character to go limp, in seconds.
constexpr float BRACED = 0.45f;
constexpr float LIMP = 0.03f;
constexpr float BRACES_FOR = 0.35f;
constexpr float GOES_LIMP_FOR = 0.9f;
/// How far on the way to how it braces the character gets.
constexpr float BRACES = 0.8f;
/// How slow the fastest part of somebody who lies still is, in metres a second, and how long they have to.
constexpr float STILL = 0.22f;
constexpr float STILL_FOR = 0.3f;
constexpr float SHORTEST_FALL = 1.0f;
constexpr float LONGEST_FALL = 4.5f;
/// How long the character needs to get ready and for the motion that gets it up to take over, in seconds.
constexpr float WAKES_FOR = 0.5f;
constexpr float RISES_FOR = 0.7f;
/// How quickly the place on the ground follows the hips: how long half of the way takes, in seconds.
constexpr float FOLLOWS = 0.08f;
/// How high over the hips a push is felt in full, in metres.
constexpr float SHOULDERS = 0.45f;

/// What takes the space of a character at `place`, whose soles are at the height `ground` in it, to the world.
Transform asTransform(const CharacterPlace& place, float ground) {
    return {
        .translation = place.m_position - Vec3{0.0f, ground, 0.0f},
        .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, place.m_heading)};
}

/// `point` of the world, seen from `place`.
Vec3 seenFrom(const Transform& place, const Vec3& point) {
    return rotate(conjugate(place.rotation), point - place.translation);
}

float ease(float share) {
    const float at = std::clamp(share, 0.0f, 1.0f);
    return at * at * (3.0f - 2.0f * at);
}

Transform between(const Transform& from, const Transform& to, float share) {
    return {
        .translation = lerp(from.translation, to.translation, share),
        .rotation = slerp(from.rotation, to.rotation, share)};
}

CharacterPlace between(const CharacterPlace& from, const CharacterPlace& to, float share) {
    CharacterPlace place = to;
    const float turn = std::remainder(to.m_heading - from.m_heading, 2.0f * std::numbers::pi_v<float>);
    place.m_position = lerp(from.m_position, to.m_position, share);
    place.m_heading = from.m_heading + turn * share;
    return place;
}

/// How fast something turns that gets from `from` to `to` in a second, about the axes of the world.
Vec3 spinOf(const Quat& from, const Quat& to) {
    Quat turn = to * conjugate(from);
    if (turn.w < 0.0f) {
        turn = {-turn.x, -turn.y, -turn.z, -turn.w};
    }
    const Vec3 axis{turn.x, turn.y, turn.z};
    const float sine = length(axis);
    return sine > 1.0e-6f ? axis * (2.0f * std::atan2(sine, turn.w) / sine) : Vec3{};
}

}  // namespace

std::unique_ptr<Tumbler> Tumbler::create(
    const Creator::BodySpace& space,
    const Creator::MotionLibrary& library,
    Junk::Physics::PhysicsWorld& world,
    std::uint8_t layer) {
    std::optional<HumanRagdoll> ragdoll = HumanRagdoll::create(space);
    if (!ragdoll.has_value()) {
        JUNK_LOG_ERROR(TAG, "createTumblerFailed: reason=joints");
        return nullptr;
    }
    std::unique_ptr<Tumbler> tumbler(new Tumbler(space, library, world, layer, *std::move(ragdoll)));
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const std::optional<std::size_t> toes = space.findJoint("toe2-1" + std::string(SIDES[side]));
        const std::optional<std::size_t> hip = space.findJoint("upperleg01" + std::string(SIDES[side]));
        if (!toes.has_value() || !hip.has_value()) {
            JUNK_LOG_ERROR(TAG, "createTumblerFailed: reason=joints");
            return nullptr;
        }
        tumbler->m_toes[side] = *toes;
        tumbler->m_hips[side] = *hip;
    }
    return tumbler;
}

Tumbler::Tumbler(
    const Creator::BodySpace& space,
    const Creator::MotionLibrary& library,
    Junk::Physics::PhysicsWorld& world,
    std::uint8_t layer,
    HumanRagdoll ragdoll) :
        m_space(space), m_library(library), m_world(world), m_layer(layer), m_human(std::move(ragdoll)) {
}

void Tumbler::setBody(const Creator::BodyShape& body, float ground, float legLength) {
    stop();
    m_human.setBody(body);
    m_rest = body.m_joints;
    m_ground = ground;
    m_legLength = legLength;
    m_watches = 0;
}

void Tumbler::watch(const Creator::Animator& animator, float seconds) {
    if (!(seconds > 0.0f)) {
        return;
    }
    m_watched[0] = m_watched[1];
    m_watched[1] = m_human.partsOf(animator.globals(), asTransform(animator.place(), m_ground));
    m_watchedFor = seconds;
    m_watches = std::min(m_watches + 1, 2);
}

bool Tumbler::fall(const Creator::Animator& animator, const Vec3& push) {
    stop();
    m_place = animator.place();
    m_place.m_onTheSpot = false;
    const Transform world = asTransform(m_place, m_ground);
    std::unique_ptr<Ragdoll::ActiveRagdoll> ragdoll = Ragdoll::ActiveRagdoll::create(
        m_world,
        m_human.description(),
        m_human.rig(),
        m_human.restPose(),
        {},
        {.m_layer = m_layer, .m_mode = Ragdoll::PartMode::POWERED, .m_angularDamping = 0.35f});
    if (ragdoll == nullptr) {
        JUNK_LOG_ERROR(TAG, "fallFailed: reason=world");
        return false;
    }
    m_parts = m_human.partsOf(animator.globals(), world);
    m_before = m_parts;
    for (std::uint32_t part = 0; part < PART_COUNT; ++part) {
        const Junk::Physics::BodyId body = ragdoll->body(part);
        const Transform& now = m_parts[part];
        Vec3 speed{};
        Vec3 spin{};
        if (m_watches > 1) {
            speed = (m_watched[1][part].translation - m_watched[0][part].translation) * (1.0f / m_watchedFor);
            spin = spinOf(m_watched[0][part].rotation, m_watched[1][part].rotation) * (1.0f / m_watchedFor);
        }
        const float up = (now.translation.y - m_parts[0].translation.y) / SHOULDERS;
        std::ignore = m_world.setTransform(body, now.translation, now.rotation);
        std::ignore = m_world.setLinearVelocity(body, speed + push * std::clamp(up, 0.0f, 1.0f));
        std::ignore = m_world.setAngularVelocity(body, spin);
    }
    ragdoll->setMode(0, Ragdoll::PartMode::LIMP);

    const Vec3 facing = rotate(world.rotation, {0.0f, 0.0f, 1.0f});
    const Vec3 way =
        push +
        (m_watches > 1 ? (m_watched[1][0].translation - m_watched[0][0].translation) * (1.0f / m_watchedFor) : Vec3{});
    const float speed = length(way);
    m_braced = m_human.braced(m_parts, speed > 0.1f ? dot(way, facing) / speed : 0.0f, BRACES);
    m_joined.clear();
    for (std::size_t joint = 0; joint < m_rest.size(); ++joint) {
        m_joined.push_back(animator.locals()[joint].rotation);
    }
    m_joints = m_joined;
    m_ragdoll = std::move(ragdoll);
    m_human.turnJoints(m_parts, m_joints);
    m_stage = Stage::FALLING;
    m_time = 0.0f;
    m_stillFor = 0.0f;
    return true;
}

void Tumbler::stop() {
    m_ragdoll.reset();
    m_next = nullptr;
    m_stage = Stage::UP;
    m_watches = 0;
}

void Tumbler::advance(float seconds) {
    if (m_stage == Stage::UP || !(seconds > 0.0f)) {
        return;
    }
    m_time += seconds;
    if (m_ragdoll != nullptr) {
        const float limp = ease((m_time - BRACES_FOR) / GOES_LIMP_FOR);
        for (std::uint32_t part = 1; part < PART_COUNT; ++part) {
            m_ragdoll->setStrength(part, BRACED + (LIMP - BRACED) * limp);
        }
        m_ragdoll->drive(m_braced, {}, seconds);
    }
    if (m_stage == Stage::WAKING && m_time >= WAKES_FOR) {
        m_stage = Stage::RISING;
        m_time = 0.0f;
    } else if (m_stage == Stage::RISING && m_time >= RISES_FOR) {
        m_stage = Stage::DONE;
    }
    if (m_stage == Stage::WAKING) {
        m_place = between(m_from, m_goal, ease(m_time / WAKES_FOR));
    } else if (m_stage == Stage::RISING || m_stage == Stage::DONE) {
        m_place = m_goal;
    }
}

void Tumbler::beforeStep() {
    if (m_ragdoll == nullptr) {
        return;
    }
    for (std::uint32_t part = 0; part < PART_COUNT; ++part) {
        m_before[part] = m_ragdoll->partTransform(part);
    }
}

void Tumbler::afterSteps(float share, float ground, float seconds) {
    if (m_ragdoll == nullptr) {
        return;
    }
    for (std::uint32_t part = 0; part < PART_COUNT; ++part) {
        m_parts[part] = between(m_before[part], m_ragdoll->partTransform(part), share);
    }
    m_joints = m_joined;
    m_human.turnJoints(m_parts, m_joints);
    const float follows = 1.0f - std::exp2(-seconds / FOLLOWS);
    const Vec3& hips = m_parts[0].translation;
    m_place.m_position = lerp(m_place.m_position, {hips.x, ground, hips.z}, follows);

    m_stillFor = fastest() < STILL ? m_stillFor + seconds : 0.0f;
    if (m_stage == Stage::FALLING && ((m_stillFor >= STILL_FOR && m_time >= SHORTEST_FALL) || m_time >= LONGEST_FALL)) {
        m_stage = Stage::LYING;
        m_time = 0.0f;
    }
}

float Tumbler::fastest() const {
    float most = 0.0f;
    for (std::uint32_t part = 0; part < PART_COUNT; ++part) {
        most = std::max(most, length(m_world.linearVelocity(m_ragdoll->body(part)).value_or(Vec3{})));
    }
    return most;
}

void Tumbler::rise(const Creator::SteeredMotionInterface& motion, const CharacterPlace& place) {
    m_ragdoll.reset();
    m_next = &motion;
    m_from = m_place;
    m_goal = place;
    m_stage = Stage::WAKING;
    m_time = 0.0f;
}

void Tumbler::setGoal(const CharacterPlace& place) noexcept {
    m_goal = place;
}

Tumbler::Stage Tumbler::stage() const noexcept {
    return m_stage;
}

bool Tumbler::isTumbling() const noexcept {
    return m_stage != Stage::UP;
}

const CharacterPlace& Tumbler::place() const noexcept {
    return m_place;
}

const Transform& Tumbler::hips() const noexcept {
    return m_parts[0];
}

std::span<const Quat> Tumbler::joints() const noexcept {
    return m_joints;
}

float Tumbler::share() const noexcept {
    switch (m_stage) {
        case Stage::RISING:
            return ease(m_time / RISES_FOR);
        case Stage::DONE:
            return 1.0f;
        default:
            return 0.0f;
    }
}

Transform Tumbler::ballOf(std::size_t side) const {
    const std::size_t foot = static_cast<std::size_t>(FEET[side]);
    const Vec3& toes = m_rest[m_toes[side]];
    const Vec3 ankle = m_rest[*m_space.findJoint("foot" + std::string(SIDES[side]))];
    const Transform& now = m_parts[foot];
    return {
        .translation = now.translation + rotate(now.rotation, Vec3{toes.x, m_ground, toes.z} - ankle),
        .rotation = now.rotation};
}

void Tumbler::sampleFallen(std::span<Transform> pose) const {
    const Transform place = asTransform(m_place, m_ground);
    for (std::size_t joint = 0; joint < m_joints.size(); ++joint) {
        pose[joint].rotation = m_joints[joint];
    }
    pose[0].rotation = normalize(conjugate(place.rotation) * m_parts[0].rotation);
    pose[0].translation = (seenFrom(place, m_parts[0].translation) - m_rest[0]) * (1.0f / m_legLength);
    const Creator::MotionRig& rig = m_library.rig();
    for (std::size_t side = 0; side < SIDES.size(); ++side) {
        const Vec3 ankle = seenFrom(place, m_parts[static_cast<std::size_t>(FEET[side])].translation);
        const Vec3 ball = seenFrom(place, ballOf(side).translation);
        const Vec3& hip = m_rest[m_hips[side]];
        pose[rig.m_ankles[side]].translation =
            Vec3{ankle.x - hip.x, ball.y - m_ground, ankle.z - hip.z} * (1.0f / m_legLength);
    }
}

void Tumbler::sample(std::span<Transform> pose) const {
    const float gone = share();
    if (gone > 0.0f && m_next != nullptr) {
        m_next->sample(pose);
        if (gone < 1.0f) {
            std::vector<Transform> fallen(pose.begin(), pose.end());
            sampleFallen(fallen);
            for (std::size_t node = 0; node < pose.size(); ++node) {
                pose[node] = between(fallen[node], pose[node], gone);
            }
        }
    } else {
        sampleFallen(pose);
    }
    for (const std::uint32_t hand : m_library.rig().m_hands) {
        pose[hand].translation.x = 1.0f + (pose[hand].translation.x - 1.0f) * gone;
    }
}

std::uint32_t Tumbler::momentIn(float) const {
    return 0;
}

void Tumbler::sampleMoment(std::uint32_t, std::span<Transform> pose) const {
    for (const std::uint32_t hand : m_library.rig().m_hands) {
        pose[hand].translation.x = 1.0f;
    }
}

float Tumbler::footing() const {
    return m_next != nullptr ? share() * m_next->footing() : 0.0f;
}

std::array<Creator::SteeredHand, 2> Tumbler::hands() const {
    return {};
}

std::array<Creator::SteeredFoot, 2> Tumbler::feet() const {
    std::array<Creator::SteeredFoot, 2> feet{};
    for (std::size_t side = 0; side < feet.size(); ++side) {
        feet[side] = {.m_share = 1.0f - share(), .m_ball = ballOf(side)};
    }
    return feet;
}

}  // namespace MakersDozen::Tumbling
