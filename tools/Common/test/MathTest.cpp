#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <numbers>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Common {
namespace {

constexpr double TOLERANCE = 1e-12;

void expectNear(const Mat3d& actual, const Mat3d& expected) {
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            EXPECT_NEAR(actual.m[row][column], expected.m[row][column], TOLERANCE) << row << "," << column;
        }
    }
}

Mat3d diagonal(double x, double y, double z) {
    Mat3d result;
    result.m = {{{x, 0.0, 0.0}, {0.0, y, 0.0}, {0.0, 0.0, z}}};
    return result;
}

Mat3d quarterTurnAboutZ() {
    Mat3d result;
    result.m = {{{0.0, -1.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}}};
    return result;
}

TEST(MathTest, QuaternionOfQuarterTurnAboutZ) {
    const Quatd q = toQuat(quarterTurnAboutZ());

    EXPECT_NEAR(q.x, 0.0, TOLERANCE);
    EXPECT_NEAR(q.y, 0.0, TOLERANCE);
    EXPECT_NEAR(q.z, std::numbers::sqrt2 / 2.0, TOLERANCE);
    EXPECT_NEAR(q.w, std::numbers::sqrt2 / 2.0, TOLERANCE);
}

TEST(MathTest, MatrixOfQuarterTurnQuaternion) {
    const Quatd q{0.0, 0.0, std::numbers::sqrt2 / 2.0, std::numbers::sqrt2 / 2.0};

    expectNear(toMat3(q), quarterTurnAboutZ());
}

TEST(MathTest, NearestRotationOfRotationIsItself) {
    expectNear(nearestRotation(quarterTurnAboutZ()), quarterTurnAboutZ());
}

TEST(MathTest, NearestRotationRemovesPositiveStretch) {
    const Mat3d stretched = quarterTurnAboutZ() * diagonal(3.0, 2.0, 1.0);

    expectNear(nearestRotation(stretched), quarterTurnAboutZ());
}

TEST(MathTest, NearestRotationOfReflectionIsProperRotation) {
    const Mat3d rotation = nearestRotation(diagonal(1.0, 2.0, -3.0));

    expectNear(rotation, diagonal(-1.0, 1.0, -1.0));
    EXPECT_NEAR(determinant(rotation), 1.0, TOLERANCE);
}

TEST(MathTest, RotationVectorIsTheAxisTimesTheAngle) {
    const Vec3d vector = toRotationVector(quarterTurnAboutZ());

    EXPECT_NEAR(vector.x, 0.0, TOLERANCE);
    EXPECT_NEAR(vector.y, 0.0, TOLERANCE);
    EXPECT_NEAR(vector.z, std::numbers::pi / 2.0, TOLERANCE);
}

TEST(MathTest, RotationOfAVectorTurnsByItsLengthAboutIt) {
    expectNear(fromRotationVector({0.0, 0.0, std::numbers::pi / 2.0}), quarterTurnAboutZ());
    expectNear(fromRotationVector({}), Mat3d{});
}

TEST(MathTest, RigidInverseUndoesTransform) {
    const RigidTransform transform{quarterTurnAboutZ(), Vec3d{1.0, 2.0, 3.0}};

    const Vec3d point = transformPoint(compose(inverse(transform), transform), Vec3d{4.0, 5.0, 6.0});

    EXPECT_NEAR(point.x, 4.0, TOLERANCE);
    EXPECT_NEAR(point.y, 5.0, TOLERANCE);
    EXPECT_NEAR(point.z, 6.0, TOLERANCE);
}

}  // namespace
}  // namespace MakersDozen::Tools::Common
