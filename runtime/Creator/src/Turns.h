#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// The shortest turn that takes the direction of `from` to the direction of `to`; none when either has no direction.
[[nodiscard]] inline Junk::Core::Quat turnBetween(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to) {
    const float scale = std::sqrt(dot(from, from) * dot(to, to));
    if (scale < 1.0e-12f) {
        return Junk::Core::Quat::identity();
    }
    const float cosine = dot(from, to) / scale;
    if (cosine < -0.9999f) {
        const Junk::Core::Vec3 helper = std::abs(from.x) < std::abs(from.y) ? Junk::Core::Vec3{1.0f, 0.0f, 0.0f}
                                                                            : Junk::Core::Vec3{0.0f, 1.0f, 0.0f};
        const Junk::Core::Vec3 axis = normalize(cross(from, helper));
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    const Junk::Core::Vec3 axis = cross(from, to) * (1.0f / scale);
    return normalize(Junk::Core::Quat{axis.x, axis.y, axis.z, 1.0f + cosine});
}

/// The turn by `radians` about the unit `axis`.
[[nodiscard]] inline Junk::Core::Quat turnAbout(const Junk::Core::Vec3& axis, float radians) {
    const float half = std::sin(radians * 0.5f);
    return {axis.x * half, axis.y * half, axis.z * half, std::cos(radians * 0.5f)};
}

/// The turn about the direction of `turn` by its length, in radians.
[[nodiscard]] inline Junk::Core::Quat turnBy(const Junk::Core::Vec3& turn) {
    const float angle = length(turn);
    return angle > 1.0e-6f ? turnAbout(turn * (1.0f / angle), angle) : Junk::Core::Quat::identity();
}

/// The turn that takes x, y and z to the unit vectors `x`, `y` and `z`, which are across one another.
[[nodiscard]] inline Junk::Core::Quat
turnOfAxes(const Junk::Core::Vec3& x, const Junk::Core::Vec3& y, const Junk::Core::Vec3& z) {
    const std::array<float, 4> squares{
        1.0f + x.x - y.y - z.z, 1.0f - x.x + y.y - z.z, 1.0f - x.x - y.y + z.z, 1.0f + x.x + y.y + z.z};
    switch (std::distance(squares.begin(), std::ranges::max_element(squares))) {
        case 0:
            return normalize(Junk::Core::Quat{squares[0], y.x + x.y, z.x + x.z, y.z - z.y});
        case 1:
            return normalize(Junk::Core::Quat{y.x + x.y, squares[1], z.y + y.z, z.x - x.z});
        case 2:
            return normalize(Junk::Core::Quat{z.x + x.z, z.y + y.z, squares[2], x.y - y.x});
        default:
            return normalize(Junk::Core::Quat{y.z - z.y, z.x - x.z, x.y - y.x, squares[3]});
    }
}

/// The transform that undoes `transform`, which does not scale.
[[nodiscard]] inline Junk::Core::Transform undone(const Junk::Core::Transform& transform) {
    const Junk::Core::Quat back = conjugate(transform.rotation);
    return {.translation = rotate(back, transform.translation) * -1.0f, .rotation = back};
}

/// `from` with a `share` of the way to `to` gone, without scale.
[[nodiscard]] inline Junk::Core::Transform
between(const Junk::Core::Transform& from, const Junk::Core::Transform& to, float share) {
    return {
        .translation = from.translation + (to.translation - from.translation) * share,
        .rotation = slerp(from.rotation, to.rotation, share)};
}

/// The angle, in radians, by which `turn` twists about the unit vector `axis`.
[[nodiscard]] inline float twistAbout(const Junk::Core::Vec3& axis, const Junk::Core::Quat& turn) {
    return 2.0f * std::atan2(Junk::Core::dot(Junk::Core::Vec3{turn.x, turn.y, turn.z}, axis), turn.w);
}

}  // namespace MakersDozen::Creator
