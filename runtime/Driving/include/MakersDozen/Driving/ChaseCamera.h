#pragma once

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Driving {

/// Looks at a vehicle from behind while it drives: it swings after the vehicle in curves, and the picture widens with
/// speed.
class ChaseCamera final {
public:
    /// Follows a vehicle with the measures `frame` that is shown at `body` and moves at `velocity` metres a second,
    /// `seconds` after the last call. The first call, and one with negative `seconds`, goes behind it at once.
    void follow(
        const Vehicles::VehicleFrame& frame,
        const Junk::Core::Transform& body,
        const Junk::Core::Vec3& velocity,
        float seconds);

    /// Goes around the vehicle by `yaw`, anticlockwise seen from above, and rises by `pitch` radians. While the vehicle
    /// drives, the camera returns behind it a moment after the last call.
    void orbit(float yaw, float pitch) noexcept;
    /// Moves closer for factors below 1, but never into the vehicle. Other factors than positive ones do nothing.
    void zoom(float factor) noexcept;

    [[nodiscard]] Junk::Core::Transform transform() const;
    [[nodiscard]] Junk::Render::Camera lens() const;

private:
    /// Which way the vehicle goes, in radians to the left of ahead.
    float m_heading = 0.0f;
    float m_yaw = 0.0f;
    float m_pitch = 0.0f;
    float m_zoom = 1.0f;
    /// How long ago the player turned the camera, in seconds.
    float m_untouched = 0.0f;
    float m_fieldOfView = 0.0f;
    bool m_isBehind = false;
    Junk::Core::Vec3 m_focus{};
    float m_distance = 6.0f;
};

}  // namespace MakersDozen::Driving
