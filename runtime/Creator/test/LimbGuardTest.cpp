#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/LimbGuard.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float BALL = 0.03f;

class LimbGuardTest : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_NE(m_guard, nullptr);
        m_guard->measure(m_body, 0.0f);
        for (const Vec3& joint : m_body.m_joints) {
            m_posed.push_back({.translation = joint});
        }
    }

    [[nodiscard]] static std::size_t joint(const char* name) {
        return Testing::bodySpace().findJoint(name).value();
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<LimbGuard> m_guard = LimbGuard::create(Testing::bodySpace());
    std::vector<Transform> m_posed;
};

TEST_F(LimbGuardTest, LetsAlonePointsBesideTheBody) {
    const float waist = m_body.m_joints[joint("spine03")].y;

    EXPECT_EQ(length(m_guard->wayOut(m_posed, {0.6f, waist, 0.0f}, BALL)), 0.0f);
    EXPECT_EQ(length(m_guard->wayOut(m_posed, {0.0f, waist, 0.6f}, BALL)), 0.0f);
}

TEST_F(LimbGuardTest, LeadsABallOutOfTheTrunk) {
    const Vec3 inside{0.08f, m_body.m_joints[joint("spine03")].y, m_body.m_joints[joint("spine03")].z};

    const Vec3 way = m_guard->wayOut(m_posed, inside, BALL);

    EXPECT_GT(way.x, 0.03f);
    EXPECT_LT(length(m_guard->wayOut(m_posed, inside + way, BALL)), 0.02f);
}

TEST_F(LimbGuardTest, FollowsAThighThatHasBeenLifted) {
    const std::size_t thigh = joint("upperleg02.L");
    const Vec3 hip = m_body.m_joints[thigh];
    const Vec3 inFront = hip + Vec3{0.0f, 0.0f, 0.25f};
    ASSERT_EQ(length(m_guard->wayOut(m_posed, inFront, BALL)), 0.0f);

    m_posed[thigh].rotation = Quat{-0.70710678f, 0.0f, 0.0f, 0.70710678f};

    EXPECT_GT(length(m_guard->wayOut(m_posed, inFront, BALL)), 0.03f);
}

TEST_F(LimbGuardTest, KeepsMoreRoomForClothes) {
    const Vec3 beside{0.10f, m_body.m_joints[joint("spine03")].y, 0.0f};
    const float bare = length(m_guard->wayOut(m_posed, beside, BALL));

    m_guard->measure(m_body, 0.02f);

    EXPECT_NEAR(length(m_guard->wayOut(m_posed, beside, BALL)), bare + 0.02f, 0.006f);
}

TEST_F(LimbGuardTest, MeasuresAnArmThatThinsTowardsTheWrist) {
    const ArmGirth& girth = m_guard->girth();

    EXPECT_GT(girth.m_elbow, girth.m_wrist);
    EXPECT_GT(girth.m_wrist, 0.015f);
    EXPECT_LT(girth.m_elbow, 0.07f);
}

}  // namespace
}  // namespace MakersDozen::Creator
