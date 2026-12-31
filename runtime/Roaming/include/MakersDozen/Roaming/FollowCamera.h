#pragma once

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/Camera.h"
#include "MakersDozen/Roaming/PhysicsFloor.h"

namespace MakersDozen::Roaming {

/// Looks at a character on foot from behind and above, wherever the player turns it. It lags a little behind steps and
/// starts, and comes closer where something is in between.
class FollowCamera final {
public:
    /// Follows a character of `height` metres whose feet are at `feet` and that moves at `velocity`, `seconds` after
    /// the last call. It does not look through the bodies of `world` that `filter` lets through. The first call, and
    /// one with negative `seconds`, goes there at once.
    void follow(
        const Junk::Core::Vec3& feet,
        const Junk::Core::Vec3& velocity,
        float height,
        float seconds,
        const Junk::Physics::PhysicsWorld& world,
        const Junk::Physics::QueryFilter& filter);

    /// Goes behind someone who faces `heading`, in radians to the left of +Z.
    void goBehind(float heading) noexcept;
    /// Goes around the character by `yaw`, anticlockwise seen from above, and rises by `pitch` radians.
    void orbit(float yaw, float pitch) noexcept;
    /// Moves closer for factors below 1. Other factors than positive ones do nothing.
    void zoom(float factor) noexcept;

    /// Which way it looks along the ground, in radians to the left of +Z.
    [[nodiscard]] float heading() const noexcept;
    [[nodiscard]] Junk::Core::Transform transform() const;
    [[nodiscard]] Junk::Render::Camera lens() const;

private:
    float m_heading = 0.0f;
    float m_pitch = 0.22f;
    float m_zoom = 1.0f;
    /// How long ago the player turned the camera, in seconds.
    float m_untouched = 0.0f;
    bool m_isThere = false;
    /// What it looks at, and from how far away.
    Junk::Core::Vec3 m_focus{};
    float m_distance = 3.4f;
};

}  // namespace MakersDozen::Roaming
