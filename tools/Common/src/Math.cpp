#include "MakersDozen/Tools/Common/Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace MakersDozen::Tools::Common {

namespace {

constexpr int JACOBI_SWEEPS = 64;
constexpr double JACOBI_TOLERANCE = 1e-30;
constexpr std::size_t QUATERNION_SIZE = 4;
constexpr double SMALLEST_SINE = 1e-12;

using Mat4x4 = std::array<std::array<double, QUATERNION_SIZE>, QUATERNION_SIZE>;

double offDiagonalSquares(const Mat4x4& a) {
    double sum = 0.0;
    for (std::size_t row = 0; row < QUATERNION_SIZE; ++row) {
        for (std::size_t column = 0; column < QUATERNION_SIZE; ++column) {
            if (row != column) {
                sum += a[row][column] * a[row][column];
            }
        }
    }
    return sum;
}

void rotateJacobi(Mat4x4& a, Mat4x4& vectors, std::size_t p, std::size_t q) {
    if (a[p][q] == 0.0) {
        return;
    }
    const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
    const double t = (theta >= 0.0 ? 1.0 : -1.0) / (std::abs(theta) + std::sqrt(theta * theta + 1.0));
    const double c = 1.0 / std::sqrt(t * t + 1.0);
    const double s = t * c;
    for (std::size_t k = 0; k < QUATERNION_SIZE; ++k) {
        const double akp = a[k][p];
        const double akq = a[k][q];
        a[k][p] = c * akp - s * akq;
        a[k][q] = s * akp + c * akq;
    }
    for (std::size_t k = 0; k < QUATERNION_SIZE; ++k) {
        const double apk = a[p][k];
        const double aqk = a[q][k];
        a[p][k] = c * apk - s * aqk;
        a[q][k] = s * apk + c * aqk;
    }
    for (std::size_t k = 0; k < QUATERNION_SIZE; ++k) {
        const double vkp = vectors[k][p];
        const double vkq = vectors[k][q];
        vectors[k][p] = c * vkp - s * vkq;
        vectors[k][q] = s * vkp + c * vkq;
    }
}

}  // namespace

Quatd normalize(const Quatd& q) {
    const double size = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (size == 0.0) {
        return Quatd{};
    }
    const double sign = q.w < 0.0 ? -1.0 : 1.0;
    return {sign * q.x / size, sign * q.y / size, sign * q.z / size, sign * q.w / size};
}

Quatd toQuat(const Mat3d& r) {
    const double trace = r.m[0][0] + r.m[1][1] + r.m[2][2];
    Quatd q;
    if (trace > 0.0) {
        const double s = std::sqrt(trace + 1.0) * 2.0;
        q = {(r.m[2][1] - r.m[1][2]) / s, (r.m[0][2] - r.m[2][0]) / s, (r.m[1][0] - r.m[0][1]) / s, 0.25 * s};
    } else if (r.m[0][0] > r.m[1][1] && r.m[0][0] > r.m[2][2]) {
        const double s = std::sqrt(1.0 + r.m[0][0] - r.m[1][1] - r.m[2][2]) * 2.0;
        q = {0.25 * s, (r.m[0][1] + r.m[1][0]) / s, (r.m[0][2] + r.m[2][0]) / s, (r.m[2][1] - r.m[1][2]) / s};
    } else if (r.m[1][1] > r.m[2][2]) {
        const double s = std::sqrt(1.0 + r.m[1][1] - r.m[0][0] - r.m[2][2]) * 2.0;
        q = {(r.m[0][1] + r.m[1][0]) / s, 0.25 * s, (r.m[1][2] + r.m[2][1]) / s, (r.m[0][2] - r.m[2][0]) / s};
    } else {
        const double s = std::sqrt(1.0 + r.m[2][2] - r.m[0][0] - r.m[1][1]) * 2.0;
        q = {(r.m[0][2] + r.m[2][0]) / s, (r.m[1][2] + r.m[2][1]) / s, 0.25 * s, (r.m[1][0] - r.m[0][1]) / s};
    }
    return normalize(q);
}

Mat3d nearestRotation(const Mat3d& a) {
    const auto& m = a.m;
    Mat4x4 k{};
    k[0][0] = m[0][0] + m[1][1] + m[2][2];
    k[0][1] = m[2][1] - m[1][2];
    k[0][2] = m[0][2] - m[2][0];
    k[0][3] = m[1][0] - m[0][1];
    k[1][1] = m[0][0] - m[1][1] - m[2][2];
    k[1][2] = m[0][1] + m[1][0];
    k[1][3] = m[0][2] + m[2][0];
    k[2][2] = -m[0][0] + m[1][1] - m[2][2];
    k[2][3] = m[1][2] + m[2][1];
    k[3][3] = -m[0][0] - m[1][1] + m[2][2];
    for (std::size_t row = 1; row < QUATERNION_SIZE; ++row) {
        for (std::size_t column = 0; column < row; ++column) {
            k[row][column] = k[column][row];
        }
    }
    Mat4x4 vectors{};
    for (std::size_t i = 0; i < QUATERNION_SIZE; ++i) {
        vectors[i][i] = 1.0;
    }
    for (int sweep = 0; sweep < JACOBI_SWEEPS && offDiagonalSquares(k) > JACOBI_TOLERANCE; ++sweep) {
        for (std::size_t p = 0; p + 1 < QUATERNION_SIZE; ++p) {
            for (std::size_t q = p + 1; q < QUATERNION_SIZE; ++q) {
                rotateJacobi(k, vectors, p, q);
            }
        }
    }
    std::size_t largest = 0;
    for (std::size_t i = 1; i < QUATERNION_SIZE; ++i) {
        if (k[i][i] > k[largest][largest]) {
            largest = i;
        }
    }
    const Quatd q{vectors[1][largest], vectors[2][largest], vectors[3][largest], vectors[0][largest]};
    return toMat3(normalize(q));
}

Vec3d toRotationVector(const Mat3d& rotation) {
    const Quatd q = toQuat(rotation);
    const Vec3d part{q.x, q.y, q.z};
    const double sine = length(part);
    return sine > SMALLEST_SINE ? part * (2.0 * std::atan2(sine, q.w) / sine) : part * 2.0;
}

Mat3d fromRotationVector(const Vec3d& vector) {
    const double angle = length(vector);
    const double share = angle > SMALLEST_SINE ? std::sin(angle / 2.0) / angle : 0.5;
    return toMat3(normalize(Quatd{vector.x * share, vector.y * share, vector.z * share, std::cos(angle / 2.0)}));
}

}  // namespace MakersDozen::Tools::Common
