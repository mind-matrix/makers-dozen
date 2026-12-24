#pragma once

#include <algorithm>
#include <cmath>

#include "Junk/Core/Quat.h"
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

}  // namespace MakersDozen::Creator
