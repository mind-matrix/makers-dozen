#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/JointRanges.h"

namespace MakersDozen::Tools::Character {
namespace {

using Common::Mat3d;
using Common::Vec3d;

constexpr double DEGREE = std::numbers::pi / 180.0;
constexpr double TOLERANCE = 1.0e-9;
constexpr double ELBOW_AT_REST = 30.0;

void addBone(Skeleton& skeleton, const std::string& name, std::string_view parent, const Vec3d& place) {
    const auto found = std::ranges::find(skeleton.m_names, parent);
    skeleton.m_parents.push_back(
        found == skeleton.m_names.end() ? -1 : static_cast<std::int32_t>(found - skeleton.m_names.begin()));
    skeleton.m_names.push_back(name);
    skeleton.m_restPoses.push_back({Mat3d{}, place});
}

/// A stick figure facing +Z whose spine is upright and whose arms hang, bent forward at the elbows.
Skeleton stickFigure() {
    Skeleton figure;
    addBone(figure, "root", "", {0.0, 1.0, 0.0});
    addBone(figure, "spine05", "root", {0.0, 1.1, 0.0});
    addBone(figure, "spine04", "spine05", {0.0, 1.2, 0.0});
    for (const std::string side : {".L", ".R"}) {
        const double sign = side == ".L" ? 1.0 : -1.0;
        const double reach = 0.25;
        addBone(figure, "clavicle" + side, "spine04", {0.05 * sign, 1.4, 0.0});
        addBone(figure, "upperarm01" + side, "clavicle" + side, {0.2 * sign, 1.4, 0.0});
        addBone(figure, "upperarm02" + side, "upperarm01" + side, {0.2 * sign, 1.25, 0.0});
        addBone(figure, "lowerarm01" + side, "upperarm02" + side, {0.2 * sign, 1.1, 0.0});
        addBone(figure, "lowerarm02" + side, "lowerarm01" + side, {0.2 * sign, 1.0, 0.1});
        addBone(
            figure,
            "wrist" + side,
            "lowerarm02" + side,
            {0.2 * sign, 1.1 - reach * std::cos(ELBOW_AT_REST * DEGREE), reach * std::sin(ELBOW_AT_REST * DEGREE)});
    }
    return figure;
}

std::size_t bone(const Skeleton& skeleton, std::string_view name) {
    return static_cast<std::size_t>(std::ranges::find(skeleton.m_names, name) - skeleton.m_names.begin());
}

class JointRangesTest : public ::testing::Test {
protected:
    [[nodiscard]] JointLimit limit(std::string_view above, std::string_view name, double share = 1.0) const {
        const auto ranges = JointRanges::builtIn();
        EXPECT_TRUE(ranges) << (ranges ? std::string() : ranges.error().m_message);
        const auto found = ranges.value().limitBetween(m_figure, bone(m_figure, above), bone(m_figure, name), share);
        EXPECT_TRUE(found.has_value()) << name;
        return found.value_or(JointLimit{});
    }

    Skeleton m_figure = stickFigure();
};

void expectDegrees(const Vec3d& radians, const Vec3d& degrees) {
    EXPECT_NEAR(radians.x / DEGREE, degrees.x, TOLERANCE);
    EXPECT_NEAR(radians.y / DEGREE, degrees.y, TOLERANCE);
    EXPECT_NEAR(radians.z / DEGREE, degrees.z, TOLERANCE);
}

TEST_F(JointRangesTest, ElbowRangeIsMeasuredFromTheBentRestPoseAndTakesTheForearmsTwist) {
    const JointLimit elbow = limit("upperarm02.L", "lowerarm01.L");

    expectDegrees(elbow.m_least, {0.0 - ELBOW_AT_REST, -28.0 - 85.0, -8.0});
    expectDegrees(elbow.m_most, {150.0 - ELBOW_AT_REST, 28.0 + 85.0, 8.0});
}

TEST_F(JointRangesTest, BendingAnElbowRaisesTheForearmForwards) {
    const JointLimit elbow = limit("upperarm02.L", "lowerarm01.L");
    const Vec3d forearm = m_figure.m_restPoses[bone(m_figure, "wrist.L")].translation -
                          m_figure.m_restPoses[bone(m_figure, "lowerarm01.L")].translation;

    const Vec3d bent = jointTurn(elbow, {60.0 * DEGREE, 0.0, 0.0}) * forearm;

    EXPECT_NEAR(bent.x, 0.0, TOLERANCE);
    EXPECT_NEAR(bent.y, 0.0, TOLERANCE);
    EXPECT_NEAR(bent.z, 0.25, TOLERANCE);
}

TEST_F(JointRangesTest, JointsBelowTheAncestorAddUp) {
    const JointLimit one = limit("spine05", "spine04");
    const JointLimit both = limit("root", "spine04");

    expectDegrees(one.m_least, {-12.0, -10.0, -11.0});
    expectDegrees(both.m_least, {-24.0, -20.0, -22.0});
    expectDegrees(both.m_most, {40.0, 20.0, 22.0});
}

TEST_F(JointRangesTest, RaisingTheShoulderAddsToTheArmsLeanNotToItsBend) {
    const JointLimit arm = limit("spine04", "upperarm01.L");

    expectDegrees(arm.m_least, {-62.0 - 12.0, -120.0 - 25.0, -80.0 - 16.0});
    expectDegrees(arm.m_most, {150.0 + 12.0, 120.0 + 25.0, 120.0 + 38.0});
}

TEST_F(JointRangesTest, TheRightSideMirrorsTheLeft) {
    const JointLimit left = limit("clavicle.L", "upperarm01.L");
    const JointLimit right = limit("clavicle.R", "upperarm01.R");

    expectDegrees(left.m_least, {-62.0, -120.0, -80.0});
    expectDegrees(right.m_least, {-62.0, -120.0, -120.0});
    expectDegrees(right.m_most, {150.0, 120.0, 80.0});
}

TEST_F(JointRangesTest, AShareNarrowsTheRangeBeforeTheRestBendIsTakenOff) {
    const JointLimit elbow = limit("upperarm02.L", "lowerarm01.L", 0.5);

    EXPECT_NEAR(elbow.m_most.x / DEGREE, 75.0 - ELBOW_AT_REST, TOLERANCE);
    EXPECT_NEAR(elbow.m_least.x / DEGREE, -ELBOW_AT_REST, TOLERANCE);
}

TEST_F(JointRangesTest, WaysOfATurnGiveTheTurnBack) {
    const JointLimit arm = limit("clavicle.R", "upperarm01.R");
    const Vec3d ways{1.1, -0.7, 0.4};

    const Vec3d found = jointWays(arm, jointTurn(arm, ways));

    EXPECT_NEAR(found.x, ways.x, TOLERANCE);
    EXPECT_NEAR(found.y, ways.y, TOLERANCE);
    EXPECT_NEAR(found.z, ways.z, TOLERANCE);
}

TEST_F(JointRangesTest, WaysBeyondTheLimitComeBackToItsEdge) {
    const JointLimit spine = limit("spine05", "spine04");

    expectDegrees(withinLimit(spine, {50.0 * DEGREE, 5.0 * DEGREE, -60.0 * DEGREE}), {20.0, 5.0, -11.0});
}

TEST_F(JointRangesTest, ABoneTheTableDoesNotNameHasNoLimit) {
    const auto ranges = JointRanges::builtIn();
    ASSERT_TRUE(ranges);
    Skeleton figure = m_figure;
    addBone(figure, "tail", "root", {0.0, 0.9, -0.1});

    EXPECT_FALSE(ranges.value().limitBetween(figure, 0, bone(figure, "tail")));
}

TEST_F(JointRangesTest, AWristWithoutFingersHasNoLimit) {
    const auto ranges = JointRanges::builtIn();
    ASSERT_TRUE(ranges);

    EXPECT_FALSE(ranges.value().limitBetween(m_figure, 0, bone(m_figure, "wrist.L")));
}

TEST_F(JointRangesTest, AFingerBendsTowardsThePalmAndCountsItsBendAtRest) {
    const double bent = 20.0 * DEGREE;
    for (const std::string side : {".L", ".R"}) {
        const double sign = side == ".L" ? 1.0 : -1.0;
        const Vec3d wrist = m_figure.m_restPoses[bone(m_figure, "wrist" + side)].translation;
        for (int finger = 2; finger <= 5; ++finger) {
            const Vec3d first = wrist + Vec3d{0.0, -0.08, 0.02 * (3 - finger)};
            const Vec3d second = first + Vec3d{0.0, -0.04, 0.0};
            const Vec3d third = second + Vec3d{-0.03 * sign * std::sin(bent), -0.03 * std::cos(bent), 0.0};
            const std::string name = "finger" + std::to_string(finger) + "-";
            addBone(m_figure, name + "1" + side, "wrist" + side, first);
            addBone(m_figure, name + "2" + side, name + "1" + side, second);
            addBone(m_figure, name + "3" + side, name + "2" + side, third);
        }

        const JointLimit middle = limit("finger3-1" + side, "finger3-2" + side);

        expectDegrees(middle.m_least, {-22.0, -12.0, -7.0});
        expectDegrees(middle.m_most, {92.0, 12.0, 7.0});
        const Vec3d tip = jointTurn(middle, {60.0 * DEGREE, 0.0, 0.0}) * Vec3d{0.0, -1.0, 0.0};
        EXPECT_NEAR(tip.x, -sign * std::sin(60.0 * DEGREE), TOLERANCE);
    }
}

TEST_F(JointRangesTest, TheBuiltInTableCoversTheJointsOfAnny) {
    auto model = AnnyModel::create(MD_TEST_ANNY_MODEL);
    ASSERT_TRUE(model) << model.error().m_message;
    auto reduction = reduceRig(model.value()->boneLabels(), model.value()->boneParents(), RigProfile::STANDARD);
    ASSERT_TRUE(reduction);
    const Skeleton anny =
        buildSkeleton(*model.value(), toGltfFrame(evaluateRestBody(*model.value(), Phenotype{})), reduction.value());
    const auto ranges = JointRanges::builtIn();
    ASSERT_TRUE(ranges) << ranges.error().m_message;

    for (const std::string name :
         {"spine05",
          "neck02",
          "head",
          "clavicle.L",
          "upperarm01.R",
          "lowerarm01.L",
          "wrist.R",
          "finger1-1.L",
          "finger4-3.R",
          "upperleg01.L",
          "lowerleg01.R",
          "foot.L"}) {
        const std::size_t joint = bone(anny, name);
        const auto limit = ranges.value().limitBetween(anny, static_cast<std::size_t>(anny.m_parents[joint]), joint);
        ASSERT_TRUE(limit.has_value()) << name;
        EXPECT_NEAR(Common::determinant(limit->m_frame), 1.0, TOLERANCE) << name;
        EXPECT_LE(limit->m_least.x, 0.0) << name;
        EXPECT_GE(limit->m_most.x, 0.0) << name;
    }
}

struct BadTable {
    std::string m_label;
    std::string m_text;
    std::string m_named;
};

class JointRangesRefusalTest : public ::testing::TestWithParam<BadTable> {};

TEST_P(JointRangesRefusalTest, NamesWhatIsWrong) {
    const auto ranges = JointRanges::parse(GetParam().m_text);

    ASSERT_FALSE(ranges);
    EXPECT_EQ(ranges.error().m_code, Common::ToolErrorCode::INVALID_DATA);
    EXPECT_NE(ranges.error().m_message.find(GetParam().m_named), std::string::npos) << ranges.error().m_message;
}

INSTANTIATE_TEST_SUITE_P(
    Tables,
    JointRangesRefusalTest,
    ::testing::Values(
        BadTable{"NotJson", "joints", "JSON"},
        BadTable{"WrongVersion", R"({"formatVersion": 2, "joints": {}})", "formatVersion"},
        BadTable{"NoJoints", R"({"formatVersion": 1, "joints": {}})", "joints"},
        BadTable{
            "MissingWay",
            R"({"formatVersion": 1, "joints": {"head": {"bend": [-1, 1], "twist": [-1, 1]}}})",
            "head"},
        BadTable{
            "LeastAboveMost",
            R"({"formatVersion": 1, "joints": {"head": {"bend": [1, -1], "twist": [0, 0], "side": [0, 0]}}})",
            "bend"},
        BadTable{
            "UnknownSpread",
            R"({"formatVersion": 1, "joints": {"upperarm02": {"bend": [0, 0], "twist": [0, 0], "side": [0, 0],
                "spreadsTwistOf": "upperarm01"}}})",
            "upperarm02"}),
    [](const ::testing::TestParamInfo<BadTable>& table) { return table.param.m_label; });

}  // namespace
}  // namespace MakersDozen::Tools::Character
