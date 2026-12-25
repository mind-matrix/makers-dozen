#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace MakersDozen::Tools::Common {

/// A double-precision 3D vector, for tool computations that must match reference data closely.
struct Vec3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    friend constexpr bool operator==(const Vec3d&, const Vec3d&) = default;
};

[[nodiscard]] constexpr Vec3d operator+(const Vec3d& a, const Vec3d& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

[[nodiscard]] constexpr Vec3d operator-(const Vec3d& a, const Vec3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

[[nodiscard]] constexpr Vec3d operator-(const Vec3d& a) {
    return {-a.x, -a.y, -a.z};
}

[[nodiscard]] constexpr Vec3d operator*(const Vec3d& a, double s) {
    return {a.x * s, a.y * s, a.z * s};
}

[[nodiscard]] constexpr Vec3d operator*(double s, const Vec3d& a) {
    return a * s;
}

[[nodiscard]] constexpr Vec3d operator/(const Vec3d& a, double s) {
    return {a.x / s, a.y / s, a.z / s};
}

[[nodiscard]] constexpr double dot(const Vec3d& a, const Vec3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] constexpr Vec3d cross(const Vec3d& a, const Vec3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

[[nodiscard]] inline double length(const Vec3d& a) {
    return std::sqrt(dot(a, a));
}

/// `a` scaled to unit length, or the zero vector when `a` is zero.
[[nodiscard]] inline Vec3d normalize(const Vec3d& a) {
    const double size = length(a);
    return size > 0.0 ? a / size : Vec3d{};
}

/// A double-precision 3x3 matrix in row-major order, applied to column vectors (`m * v`).
struct Mat3d {
    std::array<std::array<double, 3>, 3> m{{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};

    friend constexpr bool operator==(const Mat3d&, const Mat3d&) = default;
};

[[nodiscard]] constexpr Vec3d operator*(const Mat3d& a, const Vec3d& v) {
    return {
        a.m[0][0] * v.x + a.m[0][1] * v.y + a.m[0][2] * v.z,
        a.m[1][0] * v.x + a.m[1][1] * v.y + a.m[1][2] * v.z,
        a.m[2][0] * v.x + a.m[2][1] * v.y + a.m[2][2] * v.z};
}

[[nodiscard]] constexpr Mat3d operator*(const Mat3d& a, const Mat3d& b) {
    Mat3d product;
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            product.m[row][column] =
                a.m[row][0] * b.m[0][column] + a.m[row][1] * b.m[1][column] + a.m[row][2] * b.m[2][column];
        }
    }
    return product;
}

[[nodiscard]] constexpr Mat3d transpose(const Mat3d& a) {
    Mat3d result;
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            result.m[row][column] = a.m[column][row];
        }
    }
    return result;
}

[[nodiscard]] constexpr double determinant(const Mat3d& a) {
    return a.m[0][0] * (a.m[1][1] * a.m[2][2] - a.m[1][2] * a.m[2][1]) -
           a.m[0][1] * (a.m[1][0] * a.m[2][2] - a.m[1][2] * a.m[2][0]) +
           a.m[0][2] * (a.m[1][0] * a.m[2][1] - a.m[1][1] * a.m[2][0]);
}

/// The matrix whose columns are `x`, `y` and `z`.
[[nodiscard]] constexpr Mat3d fromColumns(const Vec3d& x, const Vec3d& y, const Vec3d& z) {
    Mat3d result;
    result.m = {{{x.x, y.x, z.x}, {x.y, y.y, z.y}, {x.z, y.z, z.z}}};
    return result;
}

/// Column `index` (0 to 2) of `a`.
[[nodiscard]] constexpr Vec3d column(const Mat3d& a, std::size_t index) {
    return {a.m[0][index], a.m[1][index], a.m[2][index]};
}

/// A unit rotation quaternion `w + xi + yj + zk` in double precision.
struct Quatd {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 1.0;

    friend constexpr bool operator==(const Quatd&, const Quatd&) = default;
};

[[nodiscard]] constexpr Quatd operator*(const Quatd& a, const Quatd& b) {
    return {
        a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
        a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
        a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
        a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

[[nodiscard]] constexpr Quatd conjugate(const Quatd& q) {
    return {-q.x, -q.y, -q.z, q.w};
}

/// The rotation matrix of the unit quaternion `q`.
[[nodiscard]] constexpr Mat3d toMat3(const Quatd& q) {
    const double xx = q.x * q.x;
    const double yy = q.y * q.y;
    const double zz = q.z * q.z;
    const double xy = q.x * q.y;
    const double xz = q.x * q.z;
    const double yz = q.y * q.z;
    const double wx = q.w * q.x;
    const double wy = q.w * q.y;
    const double wz = q.w * q.z;
    Mat3d result;
    result.m = {
        {{1.0 - 2.0 * (yy + zz), 2.0 * (xy - wz), 2.0 * (xz + wy)},
         {2.0 * (xy + wz), 1.0 - 2.0 * (xx + zz), 2.0 * (yz - wx)},
         {2.0 * (xz - wy), 2.0 * (yz + wx), 1.0 - 2.0 * (xx + yy)}}};
    return result;
}

/// The unit quaternion of the rotation matrix `r`, with a non-negative `w`.
[[nodiscard]] Quatd toQuat(const Mat3d& r);

/// `q` with a non-negative `w`, scaled to unit length.
[[nodiscard]] Quatd normalize(const Quatd& q);

/// The rotation matrix nearest to `a` in the Frobenius norm (special orthogonal Procrustes), by Horn's closed form:
/// the eigenvector of the largest eigenvalue of the symmetric 4x4 matrix built from `a`.
[[nodiscard]] Mat3d nearestRotation(const Mat3d& a);

/// The unit axis of `rotation` scaled by its angle in radians, from 0 to pi.
[[nodiscard]] Vec3d toRotationVector(const Mat3d& rotation);

/// The rotation whose axis and angle `vector` holds, as `toRotationVector` gives them.
[[nodiscard]] Mat3d fromRotationVector(const Vec3d& vector);

/// A rigid transform: a rotation followed by a translation.
struct RigidTransform {
    Mat3d rotation{};
    Vec3d translation{};

    friend constexpr bool operator==(const RigidTransform&, const RigidTransform&) = default;
};

[[nodiscard]] constexpr Vec3d transformPoint(const RigidTransform& t, const Vec3d& p) {
    return t.rotation * p + t.translation;
}

/// `parent` applied after `child`.
[[nodiscard]] constexpr RigidTransform compose(const RigidTransform& parent, const RigidTransform& child) {
    return {parent.rotation * child.rotation, parent.rotation * child.translation + parent.translation};
}

[[nodiscard]] constexpr RigidTransform inverse(const RigidTransform& t) {
    const Mat3d rotation = transpose(t.rotation);
    return {rotation, -(rotation * t.translation)};
}

}  // namespace MakersDozen::Tools::Common
