#include <gtest/gtest.h>

#include <array>
#include <cstdint>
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
        m_guard->measure(m_body, {});
        for (const Vec3& joint : m_body.m_joints) {
            m_posed.push_back({.translation = joint});
        }
    }

    [[nodiscard]] Vec3 wayOut(const Vec3& point, bool leansOnCloth = false) const {
        return m_guard->wayOut(m_posed, {.m_centre = point, .m_radius = BALL, .m_leansOnCloth = leansOnCloth});
    }

    /// The skin, `depth` further from the middle of the body, as a garment.
    [[nodiscard]] WornCloth clothOver(float depth, float firmness) const {
        WornCloth cloth{.m_influences = Testing::bodySpace().surface().influences(), .m_firmness = firmness};
        for (const Vec3& place : m_body.m_surface.m_positions) {
            cloth.m_positions.push_back(place + normalize(Vec3{place.x, 0.0f, place.z}) * depth);
        }
        return cloth;
    }

    [[nodiscard]] static std::size_t joint(const char* name) {
        return Testing::bodySpace().findJoint(name).value();
    }

    /// A thin thing that hangs down along the left thigh through `place`.
    [[nodiscard]] WornCloth hangingAt(const Vec3& place) {
        WornCloth hanging;
        for (float up = -0.2f; up <= 0.2f; up += 0.01f) {
            for (const float across : {-0.02f, 0.0f, 0.02f}) {
                hanging.m_positions.push_back(place + Vec3{0.0f, up, across});
                m_hangingInfluences.push_back(
                    {.m_joints = {static_cast<std::uint8_t>(joint("upperleg01.L"))}, .m_weights = {255}});
            }
        }
        hanging.m_influences = m_hangingInfluences;
        return hanging;
    }

    /// A place a little beside the left thigh.
    [[nodiscard]] Vec3 besideThigh() const {
        const Vec3 hip = m_body.m_joints[joint("upperleg01.L")];
        return {hip.x + 0.15f, hip.y - 0.18f, hip.z};
    }

    const BodyShape m_body = Testing::bodySpace().shape({});
    const std::unique_ptr<LimbGuard> m_guard = LimbGuard::create(Testing::bodySpace());
    std::vector<Transform> m_posed;
    std::vector<JointInfluences> m_hangingInfluences;
};

TEST_F(LimbGuardTest, LetsAlonePointsBesideTheBody) {
    const float waist = m_body.m_joints[joint("spine03")].y;

    EXPECT_EQ(length(wayOut({0.6f, waist, 0.0f})), 0.0f);
    EXPECT_EQ(length(wayOut({0.0f, waist, 0.6f})), 0.0f);
}

TEST_F(LimbGuardTest, LeadsABallOutOfTheTrunk) {
    const Vec3 inside{0.08f, m_body.m_joints[joint("spine03")].y, m_body.m_joints[joint("spine03")].z};

    const Vec3 way = wayOut(inside);

    EXPECT_GT(way.x, 0.03f);
    EXPECT_LT(length(wayOut(inside + way)), 0.02f);
}

TEST_F(LimbGuardTest, FollowsAThighThatHasBeenLifted) {
    const std::size_t thigh = joint("upperleg02.L");
    const Vec3 hip = m_body.m_joints[thigh];
    const Vec3 inFront = hip + Vec3{0.0f, 0.0f, 0.25f};
    ASSERT_EQ(length(wayOut(inFront)), 0.0f);

    m_posed[thigh].rotation = Quat{-0.70710678f, 0.0f, 0.0f, 0.70710678f};

    EXPECT_GT(length(wayOut(inFront)), 0.03f);
}

TEST_F(LimbGuardTest, KeepsMoreRoomForClothes) {
    const Vec3 beside{0.10f, m_body.m_joints[joint("spine03")].y, 0.0f};
    const float bare = length(wayOut(beside));

    m_guard->measure(m_body, std::array{clothOver(0.02f, 1.0f)});

    EXPECT_NEAR(length(wayOut(beside)), bare + 0.02f, 0.006f);
}

TEST_F(LimbGuardTest, LeadsABallOutOfWhatHangsAtTheBody) {
    const Vec3 beside = besideThigh();
    ASSERT_EQ(length(wayOut(beside)), 0.0f);

    m_guard->add(hangingAt(beside));
    EXPECT_GT(wayOut(beside).x, 0.5f * BALL);

    m_guard->measure(m_body, {});
    EXPECT_EQ(length(wayOut(beside)), 0.0f);
}

TEST_F(LimbGuardTest, LetsABallBeInWhatHangsAtTheBodyWhenAsked) {
    const Vec3 beside = besideThigh();

    m_guard->add(hangingAt(beside));

    const GuardedBall ball{.m_centre = beside, .m_radius = BALL, .m_ignoresHanging = true};
    EXPECT_EQ(length(m_guard->wayOut(m_posed, ball)), 0.0f);
}

TEST_F(LimbGuardTest, LetsAnArmPressLooseClothes) {
    const Vec3 beside{0.10f, m_body.m_joints[joint("spine03")].y, 0.0f};
    const float bare = length(wayOut(beside));

    m_guard->measure(m_body, std::array{clothOver(0.04f, 0.5f)});

    EXPECT_NEAR(length(wayOut(beside)), bare + 0.04f, 0.010f);
    EXPECT_NEAR(length(wayOut(beside, true)), bare + 0.02f, 0.006f);
}

TEST_F(LimbGuardTest, MeasuresTheEndsOfTheFingers) {
    for (const FingerEnd& end : m_guard->fingerEnds()) {
        EXPECT_GT(end.m_radius, 0.004f);
        EXPECT_LT(end.m_radius, 0.012f);
        EXPECT_GT(length(end.m_tip), 0.008f);
        EXPECT_LT(length(end.m_tip), 0.035f);
    }
}

TEST_F(LimbGuardTest, MeasuresAnArmThatThinsTowardsTheWrist) {
    const ArmGirth& girth = m_guard->girth();

    EXPECT_GT(girth.m_elbow, girth.m_wrist);
    EXPECT_GT(girth.m_wrist, 0.015f);
    EXPECT_LT(girth.m_elbow, 0.07f);
}

}  // namespace
}  // namespace MakersDozen::Creator
