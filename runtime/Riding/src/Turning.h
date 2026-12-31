#pragma once

#include <array>
#include <cmath>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Riding {

inline constexpr Junk::Core::Vec3 X_AXIS{1.0f, 0.0f, 0.0f};
inline constexpr Junk::Core::Vec3 Y_AXIS{0.0f, 1.0f, 0.0f};
inline constexpr Junk::Core::Vec3 Z_AXIS{0.0f, 0.0f, 1.0f};

/// The turn by `radians` about the unit `axis`.
[[nodiscard]] inline Junk::Core::Quat turnAbout(const Junk::Core::Vec3& axis, float radians) {
    return Junk::Core::Quat::fromAxisAngle(axis, radians);
}

/// What of `towards` is across the unit vector `along`, as a unit vector.
[[nodiscard]] inline Junk::Core::Vec3 across(const Junk::Core::Vec3& towards, const Junk::Core::Vec3& along) {
    const Junk::Core::Vec3 aside = towards - along * dot(towards, along);
    if (dot(aside, aside) > 1.0e-8f) {
        return normalize(aside);
    }
    const Junk::Core::Vec3 other = std::abs(along.y) < 0.9f ? Y_AXIS : X_AXIS;
    return normalize(other - along * dot(other, along));
}

/// The turn that takes +Y to the direction of `y`, and +Z as close to `z` as it goes then.
[[nodiscard]] Junk::Core::Quat framed(const Junk::Core::Vec3& y, const Junk::Core::Vec3& z);

/// How a hand is turned whose palm faces `out` and whose fingers point along `fingers`, with the axes of
/// `Creator::AttachPoint::LEFT_PALM`.
[[nodiscard]] Junk::Core::Quat palmTurned(const Junk::Core::Vec3& out, const Junk::Core::Vec3& fingers);

/// The shortest turn that takes the direction of `from` to that of `to`.
[[nodiscard]] Junk::Core::Quat turnBetween(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to);

/// The transform that undoes `transform`, which does not scale.
[[nodiscard]] inline Junk::Core::Transform undone(const Junk::Core::Transform& transform) {
    const Junk::Core::Quat back = conjugate(transform.rotation);
    return {.translation = rotate(back, transform.translation) * -1.0f, .rotation = back};
}

/// `from` with a `share` of the way to `to` gone, without scale.
[[nodiscard]] inline Junk::Core::Transform
between(const Junk::Core::Transform& from, const Junk::Core::Transform& to, float share) {
    return {
        .translation = lerp(from.translation, to.translation, share),
        .rotation = slerp(from.rotation, to.rotation, share)};
}

[[nodiscard]] inline float between(float from, float to, float share) {
    return from + (to - from) * share;
}

/// How far `turn` faces to the left of +Z, in radians.
[[nodiscard]] inline float headingOf(const Junk::Core::Quat& turn) {
    const Junk::Core::Vec3 ahead = rotate(turn, Z_AXIS);
    return std::atan2(ahead.x, ahead.z);
}

/// 0 up to 0, 1 from 1 on, and a smooth rise between them.
[[nodiscard]] inline float ease(float share) {
    const float at = std::fmin(std::fmax(share, 0.0f), 1.0f);
    return at * at * (3.0f - 2.0f * at);
}

}  // namespace MakersDozen::Riding
