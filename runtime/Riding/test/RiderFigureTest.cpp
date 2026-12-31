#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "TestPerson.h"

namespace MakersDozen::Riding {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float NEAR = 0.002f;

/// Someone who holds `pose`.
class HeldPose final : public Creator::SteeredMotionInterface {
public:
    HeldPose(const RiderFigure& figure, const RiderPose& pose) : m_figure(figure), m_pose(pose) {
    }
    void sample(std::span<Transform> nodes) const override {
        m_figure.write(m_pose, nodes);
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform> nodes) const override {
        sample(nodes);
    }
    [[nodiscard]] float footing() const override {
        return 0.0f;
    }
    [[nodiscard]] std::array<Creator::SteeredHand, 2> hands() const override {
        return {
            Creator::SteeredHand{.m_share = 1.0f, .m_wrist = m_figure.wristOf(0, m_pose.m_palms[0])},
            Creator::SteeredHand{.m_share = 1.0f, .m_wrist = m_figure.wristOf(1, m_pose.m_palms[1])}};
    }
    [[nodiscard]] std::array<Creator::SteeredFoot, 2> feet() const override {
        return {
            Creator::SteeredFoot{.m_share = 1.0f, .m_ball = m_pose.m_balls[0]},
            Creator::SteeredFoot{.m_share = 1.0f, .m_ball = m_pose.m_balls[1]}};
    }

private:
    const RiderFigure& m_figure;
    RiderPose m_pose;
};

class LevelFloor final : public Creator::FloorInterface {
public:
    [[nodiscard]] Creator::FloorSpot under(const Vec3&) const override {
        return {};
    }
};

class RiderFigureTest : public ::testing::Test {
protected:
    /// Someone on a chair with the hands ahead, palms down.
    [[nodiscard]] RiderPose onChair() const {
        const RiderFigure& figure = m_person.figure();
        RiderPose pose;
        pose.m_hips.translation = {0.0f, 0.55f, 0.0f};
        for (std::size_t side = 0; side < 2; ++side) {
            const float aside = side == 0 ? 1.0f : -1.0f;
            pose.m_balls[side] = {.translation = {0.10f * aside, 0.0f, 0.52f}};
            pose.m_palms[side] = {
                .translation = {0.18f * aside, 0.55f + 0.6f * figure.measures().m_trunk, 0.36f},
                .rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 1.5707963f)};
            pose.m_elbowsOut[side] = 0.3f;
        }
        return pose;
    }

    /// Has the person hold `pose`.
    void hold(const RiderPose& pose) const {
        const HeldPose held(m_person.figure(), pose);
        const LevelFloor floor;
        m_person.animator().steer(held, floor);
        m_person.animator().advance(1.0f / 60.0f);
    }

    const TestSupport::TestPerson m_person{{}};
};

TEST_F(RiderFigureTest, PutsThePalmsWhereThePoseHasThem) {
    const RiderPose pose = onChair();

    hold(pose);

    for (std::size_t side = 0; side < 2; ++side) {
        const Transform wrist = m_person.figure().wristOf(side, pose.m_palms[side]);
        const Transform posed = m_person.posed(side == 0 ? "wrist.L" : "wrist.R");
        EXPECT_LT(length(posed.translation - wrist.translation), NEAR) << side;
        EXPECT_GT(std::abs(dot(posed.rotation, wrist.rotation)), 0.999f) << side;
    }
}

TEST_F(RiderFigureTest, PutsTheBallsOfTheFeetWhereThePoseHasThem) {
    const RiderPose pose = onChair();

    hold(pose);

    const std::array<Transform, 2> balls = m_person.balls();
    for (std::size_t side = 0; side < 2; ++side) {
        EXPECT_LT(length(balls[side].translation - pose.m_balls[side].translation), NEAR) << side;
    }
}

TEST_F(RiderFigureTest, BendsTheKneesForwardsAndTheElbowsBackwards) {
    hold(onChair());

    for (const char* side : {".L", ".R"}) {
        const auto placeOf = [&](const char* joint) { return m_person.posed(std::string(joint) + side).translation; };
        const Vec3 thigh = lerp(placeOf("upperleg01"), placeOf("foot"), 0.5f);
        const Vec3 arm = lerp(placeOf("upperarm01"), placeOf("wrist"), 0.5f);
        EXPECT_GT(placeOf("lowerleg01").y, thigh.y) << side;
        EXPECT_LT(placeOf("lowerarm01").y, arm.y) << side;
    }
}

TEST_F(RiderFigureTest, TellsWhichWayTheForearmsPoint) {
    const RiderPose pose = onChair();

    hold(pose);

    const Vec3 forearm = normalize(m_person.posed("wrist.L").translation - m_person.posed("lowerarm01.L").translation);
    EXPECT_GT(dot(m_person.figure().forearm(pose, 0), forearm), 0.99f);
}

TEST_F(RiderFigureTest, ClosesTheFingersLessAroundAThickBar) {
    const Creator::FingerTurns thin = m_person.figure().closedAround(0, 0.010f);
    const Creator::FingerTurns thick = m_person.figure().closedAround(0, 0.030f);

    float closedThin = 0.0f;
    float closedThick = 0.0f;
    for (std::size_t joint = Creator::FINGER_JOINTS; joint < thin.size(); ++joint) {
        closedThin += std::acos(std::min(std::abs(thin[joint].w), 1.0f));
        closedThick += std::acos(std::min(std::abs(thick[joint].w), 1.0f));
    }
    EXPECT_GT(closedThin, closedThick + 0.5f);
}

TEST_F(RiderFigureTest, MeasuresLongerLimbsOnATallerBody) {
    const TestSupport::TestPerson tall{{.m_heightCentimetres = 200.0f}};

    EXPECT_GT(tall.figure().measures().m_leg, m_person.figure().measures().m_leg);
    EXPECT_GT(tall.figure().measures().m_arm, m_person.figure().measures().m_arm);
    EXPECT_GT(tall.figure().measures().m_hipsStanding, m_person.figure().measures().m_hipsStanding);
}

}  // namespace
}  // namespace MakersDozen::Riding
