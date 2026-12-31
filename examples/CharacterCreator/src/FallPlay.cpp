#include "FallPlay.h"

#include <array>
#include <cmath>
#include <memory>
#include <numbers>

#include "Junk/Animation/PathForecast.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Junk::Core::Vec3;
using Stage = Tumbling::Tumbler::Stage;

/// How fast people drop who do not land on their feet, in metres a second.
constexpr float DROPS = 6.3f;
/// How fast someone who stands is pushed over, and someone who goes, in metres a second.
constexpr float PUSH = 2.0f;
constexpr float TRIPS = 1.0f;
/// Below which speed someone stands, in metres a second.
constexpr float STANDS = 0.4f;
/// From which sides someone who stands is pushed, one after the other, in radians to the left of where they look.
constexpr std::array<float, 4> SIDES{
    0.0f,
    std::numbers::pi_v<float>,
    0.5f * std::numbers::pi_v<float>,
    -0.75f * std::numbers::pi_v<float>};
/// From how far above the hips the ground under them is looked for, in metres.
constexpr float SEARCHES = 0.1f;

}  // namespace

FallPlay::FallPlay(const Surroundings& surroundings) : m_surroundings(surroundings) {
}

std::unique_ptr<FallPlay> FallPlay::create(const Surroundings& surroundings) {
    std::unique_ptr<FallPlay> play(new FallPlay(surroundings));
    surroundings.m_world.setLayersCollide(LAYER, ON_FOOT_LAYER, false);
    play->m_tumbler =
        Tumbling::Tumbler::create(surroundings.m_space, surroundings.m_library, surroundings.m_world, LAYER);
    return play->m_tumbler == nullptr ? nullptr : std::move(play);
}

void FallPlay::setBody(const Creator::BodyShape& body, float ground) {
    m_tumbler->setBody(body, ground, m_surroundings.m_animator.legLength());
    m_surroundings.m_animator.setLooksAround(true);
    report();
}

void FallPlay::stop(const Roaming::Roamer& roamer) {
    if (isFalling()) {
        m_tumbler->stop();
        m_surroundings.m_animator.steer(roamer, roamer.floor());
        m_surroundings.m_animator.setLooksAround(true);
    }
    report();
}

void FallPlay::steer(bool asks, const Roaming::Roamer& roamer) {
    const Vec3 velocity = roamer.velocity();
    const bool drops = roamer.doing() == Roaming::Doing::FALLING && velocity.y < -DROPS;
    if (!asks && !drops) {
        return;
    }
    Vec3 push{};
    if (const float speed = std::hypot(velocity.x, velocity.z); !drops && speed > STANDS) {
        push = Vec3{velocity.x, 0.0f, velocity.z} * (TRIPS / speed);
    } else if (!drops) {
        const float way = roamer.standing().m_heading + SIDES[m_pushes++ % SIDES.size()];
        push = Vec3{std::sin(way), 0.0f, std::cos(way)} * PUSH;
    }
    if (m_tumbler->fall(m_surroundings.m_animator, push)) {
        m_surroundings.m_animator.steer(*m_tumbler, roamer.floor());
        m_surroundings.m_animator.setLooksAround(false);
    }
}

void FallPlay::watch(float seconds) {
    m_tumbler->watch(m_surroundings.m_animator, seconds);
}

void FallPlay::advance(float seconds, Roaming::Roamer& roamer) {
    if (m_tumbler->stage() == Stage::LYING) {
        if (!roamer.rise({.m_hips = m_tumbler->hips(), .m_joints = m_tumbler->joints()})) {
            const Creator::CharacterPlace& here = m_tumbler->place();
            roamer.moveTo({.m_place = here.m_position, .m_heading = here.m_heading});
        }
        m_tumbler->rise(roamer, roamer.place());
    } else if (m_tumbler->stage() == Stage::RISING) {
        roamer.advance(seconds, {});
        m_tumbler->setGoal(roamer.place());
    }
    m_tumbler->advance(seconds);
}

void FallPlay::beforeStep() {
    m_tumbler->beforeStep();
}

void FallPlay::afterSteps(float share, float seconds, const Roaming::Roamer& roamer) {
    if (isFalling()) {
        const Vec3 above = m_tumbler->hips().translation + Vec3{0.0f, SEARCHES, 0.0f};
        m_tumbler->afterSteps(share, roamer.floor().under(above).m_height, seconds);
        if (m_tumbler->stage() == Stage::DONE) {
            stop(roamer);
        }
    }
    report();
}

bool FallPlay::isFalling() const noexcept {
    return m_tumbler->isTumbling();
}

bool FallPlay::isPhysical() const noexcept {
    return m_tumbler->stage() == Stage::FALLING || m_tumbler->stage() == Stage::LYING;
}

const Creator::CharacterPlace& FallPlay::place() const noexcept {
    return m_tumbler->place();
}

void FallPlay::report() {
    if (const std::string_view now = isFalling() ? "down" : "up"; now != m_reported) {
        m_reported = now;
        m_surroundings.m_port.report("fall", now);
    }
}

}  // namespace MakersDozen::CharacterCreator
