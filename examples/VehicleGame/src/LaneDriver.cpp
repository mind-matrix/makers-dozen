#include "LaneDriver.h"

#include <algorithm>
#include <cmath>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::VehicleGame {

using Junk::Core::Vec3;

namespace {

/// The angle to the lane at which a driver returns to its middle, in radians for each metre, and at most.
constexpr float RETURN = 0.05f;
constexpr float SHARPEST_RETURN = 0.25f;
/// How far the steering wheel turns for each radian that the vehicle points the wrong way.
constexpr float STEERING = 1.6f;
/// How much of the throttle is used for each metre a second that is missing.
constexpr float EAGERNESS = 0.3f;
/// The free road a driver wants ahead at rest, in metres, and for each metre a second.
constexpr float LEAST_GAP = 9.0f;
constexpr float SECONDS_OF_GAP = 1.4f;

}  // namespace

Driving::Controls laneControls(const Lane& lane, const Junk::Core::Transform& body, float speed, float gap) {
    const float way = lane.m_goesAhead ? 1.0f : -1.0f;
    const Vec3 ahead = rotate(body.rotation, Vec3{0.0f, 0.0f, way});
    const float heading = std::atan2(ahead.x, ahead.z);
    const float away = (lane.m_across - body.translation.x) * way;
    const float wanted = std::clamp(away * RETURN, -SHARPEST_RETURN, SHARPEST_RETURN);
    const float steer = std::clamp((wanted - heading) * STEERING, -1.0f, 1.0f);
    if (gap < LEAST_GAP + SECONDS_OF_GAP * speed) {
        return {.m_steer = steer, .m_brake = 1.0f};
    }
    return {.m_throttle = std::clamp((lane.m_speed - speed) * EAGERNESS, 0.0f, 1.0f), .m_steer = steer};
}

}  // namespace MakersDozen::VehicleGame
