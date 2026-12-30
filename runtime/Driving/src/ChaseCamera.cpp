#include "MakersDozen/Driving/ChaseCamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Driving {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

namespace {

constexpr float HALF_TURN = std::numbers::pi_v<float>;
constexpr float USUAL_PITCH = 0.20f;
constexpr float LOWEST_PITCH = -0.06f;
constexpr float HIGHEST_PITCH = 1.30f;
constexpr float CLOSEST = 0.45f;
constexpr float FARTHEST = 3.0f;
/// The distance to the middle of the vehicle, in lengths of the vehicle, and what is added to it, in metres.
constexpr float LENGTHS = 0.95f;
constexpr float MORE = 2.4f;
/// How high the point it looks at is, as a share of the height of the roof.
constexpr float FOCUS_HEIGHT = 0.80f;
/// How high that is up a mast at least, and how much farther away a mast has the camera stand, against its height.
constexpr float FOCUS_ON_MAST = 0.40f;
constexpr float AWAY_FROM_MAST = 0.56f;
constexpr float LOWEST_EYE = 0.35f;
/// The share of the span of an aircraft that it shows, and the narrowest picture that counts.
constexpr float SPAN_SHOWN = 0.78f;
constexpr float NARROWEST = 0.3f;
/// How much of the climb of a plane it follows, and how far up and down it looks then.
constexpr float FOLLOWS_CLIMB = 0.8f;
constexpr float STEEPEST = 1.35f;
/// How near and how far things are that it shows, against its distance and in metres, and how far around an aircraft.
constexpr float NEAREST = 0.012f;
constexpr float NEAR_PLANE = 0.1f;
constexpr float FAR_PLANE = 1000.0f;
constexpr float FAR_BELOW = 40000.0f;
/// The field of view at rest and what the speed `FAST` adds to it.
constexpr float FIELD_OF_VIEW = 0.80f;
constexpr float WIDENING = 0.24f;
constexpr float FAST = 50.0f;
/// The speed in metres a second above which the camera looks where the vehicle goes rather than where it points.
constexpr float GOING = 4.0f;
constexpr float SWING_RATE = 4.5f;
constexpr float WIDEN_RATE = 2.0f;
/// How long after the player last turned the camera it starts to return, in seconds, and how quickly.
constexpr float PATIENCE = 1.5f;
constexpr float RETURN_RATE = 2.5f;

float shareAfter(float rate, float seconds) {
    return 1.0f - std::exp(-rate * seconds);
}

float headingOf(const Vec3& way) {
    return std::atan2(way.x, way.z);
}

}  // namespace

void ChaseCamera::follow(
    const Vehicles::VehicleFrame& frame,
    const Transform& body,
    const Vec3& velocity,
    float seconds) {
    const Vec3 ahead = rotate(body.rotation, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 level{velocity.x, 0.0f, velocity.z};
    const float speed = length(level);
    const bool goesAhead = dot(level, ahead) > GOING;
    const float heading = headingOf(goesAhead ? level : ahead);
    const float widened = FIELD_OF_VIEW + WIDENING * std::min(speed / FAST, 1.0f);
    const float mast = frame.m_boat.m_mastTop.y;
    m_focus = body.translation + Vec3{0.0f, std::max(FOCUS_HEIGHT * frame.m_roofHeight, FOCUS_ON_MAST * mast), 0.0f};
    m_distance = LENGTHS * (frame.m_nose - frame.m_tail) + MORE + AWAY_FROM_MAST * mast;
    const bool flies = Vehicles::isAircraft(frame.m_style);
    m_farthest = flies ? FAR_BELOW : FAR_PLANE;
    float climb = 0.0f;
    if (flies) {
        const float span = 2.0f * std::max(frame.m_aircraft.m_halfSpan, frame.m_aircraft.m_rotorRadius);
        m_distance = std::max(m_distance, SPAN_SHOWN * span / (2.0f * std::tan(0.5f * FIELD_OF_VIEW) * m_clearWidth));
        climb =
            Vehicles::isHelicopter(frame.m_style) || !goesAhead ? 0.0f : FOLLOWS_CLIMB * std::atan2(velocity.y, speed);
    }
    if (!m_isBehind || seconds < 0.0f) {
        m_isBehind = true;
        m_heading = heading;
        m_yaw = 0.0f;
        m_pitch = USUAL_PITCH;
        m_climb = climb;
        m_fieldOfView = widened;
        return;
    }
    m_heading += std::remainder(heading - m_heading, 2.0f * HALF_TURN) * shareAfter(SWING_RATE, seconds);
    m_climb += (climb - m_climb) * shareAfter(SWING_RATE, seconds);
    m_fieldOfView += (widened - m_fieldOfView) * shareAfter(WIDEN_RATE, seconds);
    m_untouched += seconds;
    if (m_untouched > PATIENCE && speed > GOING) {
        const float share = shareAfter(RETURN_RATE, seconds);
        m_yaw -= m_yaw * share;
        m_pitch += (USUAL_PITCH - m_pitch) * share;
    }
}

void ChaseCamera::setClearWidth(float width) noexcept {
    m_clearWidth = std::max(width, NARROWEST);
}

void ChaseCamera::orbit(float yaw, float pitch) noexcept {
    m_yaw = std::remainder(m_yaw + yaw, 2.0f * HALF_TURN);
    m_pitch = std::clamp(m_pitch + pitch, LOWEST_PITCH, HIGHEST_PITCH);
    m_untouched = 0.0f;
}

void ChaseCamera::zoom(float factor) noexcept {
    if (factor > 0.0f) {
        m_zoom = std::clamp(m_zoom * factor, CLOSEST, FARTHEST);
    }
}

Transform ChaseCamera::transform() const {
    const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, m_heading + HALF_TURN + m_yaw) *
                      Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -std::clamp(m_pitch - m_climb, -STEEPEST, STEEPEST));
    Vec3 eye = m_focus + rotate(turn, Vec3{0.0f, 0.0f, m_distance * m_zoom});
    eye.y = std::max(eye.y, LOWEST_EYE);
    return {.translation = eye, .rotation = turn};
}

Junk::Render::Camera ChaseCamera::lens() const {
    return {
        .verticalFovRadians = m_fieldOfView,
        .nearZ = std::max(NEAR_PLANE, NEAREST * m_distance * m_zoom),
        .farZ = m_farthest};
}

}  // namespace MakersDozen::Driving
