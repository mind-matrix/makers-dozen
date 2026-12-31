#include "Turning.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Riding {

using Junk::Core::Quat;
using Junk::Core::Vec3;

Quat framed(const Vec3& y, const Vec3& z) {
    const Vec3 up = normalize(y);
    const Vec3 ahead = across(z, up);
    const Vec3 aside = cross(up, ahead);
    const std::array<float, 4> squares{
        1.0f + aside.x - up.y - ahead.z,
        1.0f - aside.x + up.y - ahead.z,
        1.0f - aside.x - up.y + ahead.z,
        1.0f + aside.x + up.y + ahead.z};
    switch (std::distance(squares.begin(), std::ranges::max_element(squares))) {
        case 0:
            return normalize(Quat{squares[0], up.x + aside.y, ahead.x + aside.z, up.z - ahead.y});
        case 1:
            return normalize(Quat{up.x + aside.y, squares[1], ahead.y + up.z, ahead.x - aside.z});
        case 2:
            return normalize(Quat{ahead.x + aside.z, ahead.y + up.z, squares[2], aside.y - up.x});
        default:
            return normalize(Quat{up.z - ahead.y, ahead.x - aside.z, aside.y - up.x, squares[3]});
    }
}

Quat palmTurned(const Vec3& out, const Vec3& fingers) {
    const Vec3 facing = normalize(out);
    return framed(across(fingers, facing), facing);
}

Quat turnBetween(const Vec3& from, const Vec3& to) {
    const float scale = std::sqrt(dot(from, from) * dot(to, to));
    if (scale < 1.0e-12f) {
        return Quat::identity();
    }
    const float cosine = dot(from, to) / scale;
    if (cosine < -0.9999f) {
        const Vec3 axis = across(X_AXIS, normalize(from));
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    const Vec3 axis = cross(from, to) * (1.0f / scale);
    return normalize(Quat{axis.x, axis.y, axis.z, 1.0f + cosine});
}

}  // namespace MakersDozen::Riding
