#include <gtest/gtest.h>

#include <string>
#include <string_view>

#include "MakersDozen/Tools/Motion/AsfAmcReader.h"
#include "MakersDozen/Tools/Motion/BvhReader.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::Vec3d;

constexpr double TOLERANCE = 1e-9;

void expectNear(const Vec3d& actual, const Vec3d& expected) {
    EXPECT_NEAR(actual.x, expected.x, TOLERANCE);
    EXPECT_NEAR(actual.y, expected.y, TOLERANCE);
    EXPECT_NEAR(actual.z, expected.z, TOLERANCE);
}

/// The world position of joint `name` at `frame`.
Vec3d jointPosition(const MotionTake& take, std::string_view name, std::size_t frame) {
    const auto joint = findJoint(take.m_skeleton, name);
    EXPECT_TRUE(joint.has_value()) << name;
    return worldPose(take.m_skeleton, framePose(take, frame))[joint.value_or(0)].translation;
}

// A hip with a chest above it. Frame 0 moves the hip to (1, 2, 3); frame 1 turns it 90 degrees about Z, which carries
// the chest from straight up to -X; frame 2 turns the chest 90 degrees about Z and then X in that listed order, which
// points it along +Z (X first and then Z would point it along -X).
constexpr std::string_view CHAIN_BVH = R"(HIERARCHY
ROOT Hips
{
  OFFSET 0 0 0
  CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation
  JOINT Chest
  {
    OFFSET 0 10 0
    CHANNELS 3 Zrotation Xrotation Yrotation
    End Site
    {
      OFFSET 0 5 0
    }
  }
}
MOTION
Frames: 3
Frame Time: 0.05
1 2 3 0 0 0 0 0 0
0 0 0 90 0 0 0 0 0
0 0 0 0 0 0 90 90 0
)";

TEST(BvhReaderTest, ReadsTheJointsEndSitesAndFrameTime) {
    const auto take = readBvh(CHAIN_BVH);
    ASSERT_TRUE(take) << take.error().m_message;
    EXPECT_EQ(take.value().m_skeleton.m_names, (std::vector<std::string>{"Hips", "Chest", "Chest_end"}));
    EXPECT_EQ(take.value().m_skeleton.m_parents, (std::vector<std::int32_t>{-1, 0, 1}));
    expectNear(take.value().m_skeleton.m_offsets[2], {0.0, 5.0, 0.0});
    EXPECT_DOUBLE_EQ(take.value().m_frameSeconds, 0.05);
    EXPECT_EQ(frameCount(take.value()), 3u);
}

TEST(BvhReaderTest, PositionChannelsMoveTheRoot) {
    const auto take = readBvh(CHAIN_BVH);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "Hips", 0), {1.0, 2.0, 3.0});
    expectNear(jointPosition(take.value(), "Chest", 0), {1.0, 12.0, 3.0});
    expectNear(jointPosition(take.value(), "Chest_end", 0), {1.0, 17.0, 3.0});
}

TEST(BvhReaderTest, RotationsAreInDegreesAndTurnTheChildren) {
    const auto take = readBvh(CHAIN_BVH);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "Chest", 1), {-10.0, 0.0, 0.0});
    expectNear(jointPosition(take.value(), "Chest_end", 1), {-15.0, 0.0, 0.0});
}

TEST(BvhReaderTest, RotationChannelsComposeInTheOrderListed) {
    const auto take = readBvh(CHAIN_BVH);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "Chest_end", 2), {0.0, 10.0, 5.0});
}

TEST(BvhReaderTest, RefusesAFrameWithTooFewValues) {
    std::string text(CHAIN_BVH);
    text.replace(text.find("1 2 3 0 0 0 0 0 0"), 17, "1 2 3 0 0 0 0 0");
    const auto take = readBvh(text);
    ASSERT_FALSE(take);
    EXPECT_EQ(take.error().m_code, ToolErrorCode::INVALID_DATA);
}

TEST(BvhReaderTest, RefusesTextWithoutMotion) {
    const std::string text(CHAIN_BVH.substr(0, CHAIN_BVH.find("MOTION")));
    const auto take = readBvh(text);
    ASSERT_FALSE(take);
    EXPECT_EQ(take.error().m_code, ToolErrorCode::INVALID_DATA);
}

// A thigh pointing along +Z whose axis frame is turned 90 degrees about Z, and a shin pointing down. The thigh's X
// rotation is about its own axis frame's X, which is the world's +Y.
constexpr std::string_view LEG_ASF = R"(:version 1.10
:name test
:units
  mass 1.0
  length 0.45
  angle deg
:documentation
  A made-up leg for tests.
:root
   order TX TY TZ RX RY RZ
   axis XYZ
   position 0 0 0
   orientation 0 0 0
:bonedata
  begin
     id 1
     name lfemur
     direction 0 0 1
     length 10
     axis 0 0 90  XYZ
    dof rx ry rz
    limits (-160.0 20.0)
           (-70.0 70.0)
           (-60.0 70.0)
  end
  begin
     id 2
     name ltibia
     direction 0 -1 0
     length 8
     axis 0 0 0 XYZ
    dof rx
    limits (-10.0 170.0)
  end
:hierarchy
  begin
    root lfemur
    lfemur ltibia
  end
)";

constexpr std::string_view LEG_AMC = R"(#!OML:ASF test.asf
:FULLY-SPECIFIED
:DEGREES
1
root 1 2 3 0 0 0
lfemur 0 0 0
ltibia 0
2
root 0 0 0 0 0 0
lfemur 0 0 0
ltibia 90
3
root 0 0 0 0 0 0
lfemur 90 0 0
ltibia 0
)";

TEST(AsfAmcReaderTest, PlacesAJointAtTheStartOfEachBoneAndTheEndOfTheLast) {
    const auto take = readAsfAmc(LEG_ASF, LEG_AMC, 1.0 / 120.0);
    ASSERT_TRUE(take) << take.error().m_message;
    EXPECT_EQ(take.value().m_skeleton.m_names, (std::vector<std::string>{"root", "lfemur", "ltibia", "ltibia_end"}));
    EXPECT_EQ(take.value().m_skeleton.m_parents, (std::vector<std::int32_t>{-1, 0, 1, 2}));
    expectNear(take.value().m_skeleton.m_offsets[2], {0.0, 0.0, 10.0});
    expectNear(take.value().m_skeleton.m_offsets[3], {0.0, -8.0, 0.0});
    EXPECT_EQ(frameCount(take.value()), 3u);
    EXPECT_DOUBLE_EQ(take.value().m_frameSeconds, 1.0 / 120.0);
}

TEST(AsfAmcReaderTest, TheRootTakesItsTranslation) {
    const auto take = readAsfAmc(LEG_ASF, LEG_AMC, 1.0 / 120.0);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "ltibia", 0), {1.0, 2.0, 13.0});
    expectNear(jointPosition(take.value(), "ltibia_end", 0), {1.0, -6.0, 13.0});
}

TEST(AsfAmcReaderTest, ABoneWithOneDegreeOfFreedomTurnsAboutIt) {
    const auto take = readAsfAmc(LEG_ASF, LEG_AMC, 1.0 / 120.0);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "ltibia_end", 1), {0.0, 0.0, 2.0});
}

TEST(AsfAmcReaderTest, RotationsAreAboutTheBonesAxisFrame) {
    const auto take = readAsfAmc(LEG_ASF, LEG_AMC, 1.0 / 120.0);
    ASSERT_TRUE(take);
    expectNear(jointPosition(take.value(), "ltibia", 2), {10.0, 0.0, 0.0});
}

TEST(AsfAmcReaderTest, RefusesAFrameThatLeavesOutABone) {
    std::string amc(LEG_AMC);
    amc.erase(amc.rfind("ltibia 0"));
    const auto take = readAsfAmc(LEG_ASF, amc, 1.0 / 120.0);
    ASSERT_FALSE(take);
    EXPECT_EQ(take.error().m_code, ToolErrorCode::INVALID_DATA);
}

TEST(AsfAmcReaderTest, RefusesATranslationDegreeOfFreedomOnABone) {
    std::string asf(LEG_ASF);
    asf.replace(asf.find("dof rx\n"), 7, "dof tx\n");
    const auto take = readAsfAmc(asf, LEG_AMC, 1.0 / 120.0);
    ASSERT_FALSE(take);
    EXPECT_EQ(take.error().m_code, ToolErrorCode::INVALID_DATA);
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
