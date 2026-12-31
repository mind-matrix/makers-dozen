#include "MakersDozen/Roaming/FollowCamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float HALF_TURN = std::numbers::pi_v<float>;
/// How far away the camera is, against the height of the character, and how much the player can change that.
constexpr float AWAY = 2.1f;
constexpr float CLOSEST = 0.45f;
constexpr float FARTHEST = 2.5f;
/// How high up the character it looks, as a share of the height.
constexpr float LOOKS_AT = 0.78f;
constexpr float LOWEST_PITCH = -0.35f;
constexpr float HIGHEST_PITCH = 1.3f;
/// Within how many seconds about half of the way to the character is gone, along the ground and up.
constexpr float FOLLOWS = 0.05f;
constexpr float RISES = 0.12f;
/// Within how many seconds about half of the distance is won back behind something that was in between, and how far it
/// stays from such things, in metres.
constexpr float RETURNS = 0.25f;
constexpr float KEEPS_OFF = 0.18f;
constexpr float NEAREST = 0.35f;
/// How heavy something loose is at most, in kilograms, that may come between the camera and the character.
constexpr float LIGHT = 100.0f;
/// How long after the player last turned the camera it swings behind a character that goes away from it, and by how
/// many radians for each metre it goes, at most: its way bends with the camera while the player steers aside. It leaves
/// whoever goes across its view or towards it alone.
constexpr float PATIENCE = 1.6f;
constexpr float SWINGS = 0.12f;
/// How far beside the middle of the character it looks over the shoulder, how much higher and from how far behind,
/// against the height of the character, and within how many seconds about half of the way there is gone.
constexpr float BESIDE = 0.28f;
constexpr float HIGHER = 0.10f;
constexpr float CLOSE = 0.72f;
constexpr float COMES_OVER = 0.07f;
/// How far down it looks over the shoulder, in radians, until the player turns it.
constexpr float LEVEL = 0.02f;
constexpr float FIELD_OF_VIEW = 0.85f;
constexpr float NEAR_PLANE = 0.05f;
constexpr float FAR_PLANE = 800.0f;

float gone(float halfLife, float seconds) {
    return 1.0f - std::exp2(-seconds / halfLife);
}

/// Up to which share of `way` one sees along it from `from`. Light things do not count.
float seenOf(
    const Vec3& way,
    const Vec3& from,
    const Junk::Physics::PhysicsWorld& world,
    const Junk::Physics::QueryFilter& filter) {
    for (const Junk::Physics::RayHit& hit : world.castRayAll(from, way, filter)) {
        const bool isLoose = world.motionType(hit.m_body) == Junk::Physics::MotionType::DYNAMIC;
        if (!isLoose || world.mass(hit.m_body).value_or(0.0f) > LIGHT) {
            return hit.m_fraction;
        }
    }
    return 1.0f;
}

}  // namespace

void FollowCamera::follow(
    const Vec3& feet,
    const Vec3& velocity,
    float height,
    float seconds,
    const Junk::Physics::PhysicsWorld& world,
    const Junk::Physics::QueryFilter& filter) {
    const Vec3 focus = feet + Vec3{0.0f, LOOKS_AT * height, 0.0f};
    const bool jumps = !m_isThere || seconds < 0.0f;
    m_isThere = true;
    if (jumps) {
        m_focus = focus;
    } else {
        const Vec3 way = focus - m_focus;
        const float along = gone(FOLLOWS, seconds);
        m_focus = m_focus + Vec3{way.x * along, way.y * gone(RISES, seconds), way.z * along};
        m_untouched += seconds;
        if (m_untouched > PATIENCE && !m_looksOver) {
            const float off = std::remainder(std::atan2(velocity.x, velocity.z) - m_heading, 2.0f * HALF_TURN);
            const float metres = std::hypot(velocity.x, velocity.z) * seconds;
            m_heading += std::cos(off) > 0.0f ? SWINGS * metres * std::sin(2.0f * off) : 0.0f;
        }
    }

    const float share = m_looksOver ? 1.0f : 0.0f;
    if (m_levels) {
        const float along = jumps ? 1.0f : gone(COMES_OVER, seconds);
        const Vec3 way = m_at.value_or(Vec3{}) - m_focus - m_aside;
        const float down = m_at.has_value() ? std::atan2(-way.y, std::hypot(way.x, way.z)) : LEVEL;
        const float aside = m_at.has_value() ? std::atan2(way.x, way.z) - m_heading : 0.0f;
        m_pitch += (std::clamp(down, LOWEST_PITCH, HIGHEST_PITCH) - m_pitch) * along;
        m_heading += std::remainder(aside, 2.0f * HALF_TURN) * along;
    }
    m_over = jumps ? share : m_over + (share - m_over) * gone(COMES_OVER, seconds);
    const Quat turn = transform().rotation;
    const Vec3 aside = rotate(turn, normalize(Vec3{BESIDE, HIGHER, 0.0f}));
    const float shoulder = std::hypot(BESIDE, HIGHER) * height * m_over;
    const std::optional<Junk::Physics::RayHit> beside = world.castRay(m_focus, aside * (shoulder + KEEPS_OFF), filter);
    m_aside = aside *
              (beside.has_value() ? std::max(beside->m_fraction * (shoulder + KEEPS_OFF) - KEEPS_OFF, 0.0f) : shoulder);

    const float away = AWAY * height * m_zoom;
    const float wanted = away + (std::min(CLOSE * height, away) - away) * m_over;
    const Vec3 back = rotate(turn, Vec3{0.0f, 0.0f, 1.0f});
    const float seen = seenOf(back * (wanted + KEEPS_OFF), m_focus + m_aside, world, filter);
    const float free = std::max(seen * (wanted + KEEPS_OFF) - KEEPS_OFF, NEAREST);
    m_distance = jumps || free < m_distance ? free : m_distance + (free - m_distance) * gone(RETURNS, seconds);
}

void FollowCamera::goBehind(float heading) noexcept {
    m_heading = heading;
}

void FollowCamera::orbit(float yaw, float pitch) noexcept {
    m_heading = std::remainder(m_heading + yaw, 2.0f * HALF_TURN);
    m_pitch = std::clamp(m_pitch + pitch, LOWEST_PITCH, HIGHEST_PITCH);
    m_untouched = 0.0f;
    m_levels = false;
}

void FollowCamera::lookOver(bool isOver, const std::optional<Vec3>& at) noexcept {
    m_at = isOver && !m_looksOver ? at : m_at;
    m_levels = isOver && (m_levels || !m_looksOver);
    m_looksOver = isOver;
}

void FollowCamera::zoom(float factor) noexcept {
    if (factor > 0.0f) {
        m_zoom = std::clamp(m_zoom * factor, CLOSEST, FARTHEST);
    }
}

float FollowCamera::heading() const noexcept {
    return m_heading;
}

Transform FollowCamera::transform() const {
    const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_heading + HALF_TURN) *
                      Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -m_pitch);
    return {.translation = m_focus + m_aside + rotate(turn, Vec3{0.0f, 0.0f, m_distance}), .rotation = turn};
}

Junk::Render::Camera FollowCamera::lens() const {
    return {.verticalFovRadians = FIELD_OF_VIEW, .nearZ = NEAR_PLANE, .farZ = FAR_PLANE};
}

}  // namespace MakersDozen::Roaming
