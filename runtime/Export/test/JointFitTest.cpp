#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <vector>

#include "Junk/Core/Quat.h"
#include "MakersDozen/Export/JointFit.h"

namespace MakersDozen::Export {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

/// The corners of a box of 1 by 2 by 3.
const std::vector<Vec3> BOX{
    {0.0f, 0.0f, 0.0f},
    {1.0f, 0.0f, 0.0f},
    {0.0f, 2.0f, 0.0f},
    {1.0f, 2.0f, 0.0f},
    {0.0f, 0.0f, 3.0f},
    {1.0f, 0.0f, 3.0f},
    {0.0f, 2.0f, 3.0f},
    {1.0f, 2.0f, 3.0f}};

std::vector<Vec3> movedBy(const Transform& movement, const std::vector<Vec3>& points) {
    std::vector<Vec3> moved;
    std::ranges::transform(
        points, std::back_inserter(moved), [&](const Vec3& point) { return transformPoint(movement, point); });
    return moved;
}

void expectClose(const Vec3& a, const Vec3& b, float tolerance) {
    EXPECT_NEAR(a.x, b.x, tolerance);
    EXPECT_NEAR(a.y, b.y, tolerance);
    EXPECT_NEAR(a.z, b.z, tolerance);
}

TEST(GroupPointsTest, PutsEveryPointIntoOneGroupOfNeighbours) {
    std::vector<Vec3> points;
    for (int at = 0; at < 20; ++at) {
        const float side = at % 2 == 0 ? 0.0f : 10.0f;
        points.push_back({side + 0.01f * static_cast<float>(at), 0.0f, 0.0f});
    }
    const std::vector<std::vector<std::uint32_t>> groups = groupPoints(points, 2);
    ASSERT_EQ(groups.size(), 2u);
    for (const std::vector<std::uint32_t>& group : groups) {
        EXPECT_EQ(group.size(), 10u);
        EXPECT_TRUE(std::ranges::all_of(group, [&](std::uint32_t at) { return at % 2 == group.front() % 2; }));
    }
    EXPECT_LE(groupPoints(std::vector<Vec3>(5), 3).size(), 1u);
    EXPECT_TRUE(groupPoints({}, 3).empty());
}

TEST(FitMovementTest, FindsTurnPlaceAndSize) {
    const Transform movement{
        .translation = {3.0f, -1.0f, 0.5f},
        .rotation = Quat::fromAxisAngle(normalize(Vec3{1.0f, 2.0f, -0.5f}), 1.2f),
        .scale = {1.3f, 1.3f, 1.3f}};
    const Transform found = fitMovement(BOX, movedBy(movement, BOX), movement.rotation, true);
    for (const Vec3& point : BOX) {
        expectClose(transformPoint(found, point), transformPoint(movement, point), 1.0e-4f);
    }
}

TEST(FitMovementTest, TakesTheUsualTurnAroundALine) {
    const std::vector<Vec3> line{{0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 2.0f, 0.0f}};
    const Quat usual = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.8f);
    const Transform found = fitMovement(line, line, usual, false);
    expectClose(rotate(found.rotation, {1.0f, 0.0f, 0.0f}), rotate(usual, {1.0f, 0.0f, 0.0f}), 1.0e-3f);
}

TEST(SolveInfluencesTest, FindsTheSharesThatMadeTheMovement) {
    JointMoments moments{.m_joints = 3};
    for (int moment = 0; moment < 8; ++moment) {
        const auto at = static_cast<float>(moment);
        moments.m_moved.push_back({.translation = {0.1f * at, 0.0f, 0.0f}});
        moments.m_moved.push_back({.rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, 0.2f * at)});
        moments.m_moved.push_back({.translation = {0.0f, 0.05f * at * at, 0.1f}});
    }
    const Vec3 rest{0.4f, 0.3f, 0.0f};
    std::vector<Vec3> goals;
    for (std::size_t moment = 0; moment < 8; ++moment) {
        goals.push_back(
            transformPoint(moments.at(moment, 0), rest) * 0.25f + transformPoint(moments.at(moment, 1), rest) * 0.75f);
    }
    const std::vector<std::uint16_t> candidates{0, 1, 2};
    const Influences usual{.m_joints = {2}, .m_weights = {1.0f}};
    const Influences found = solveInfluences(rest, goals, candidates, moments, usual, 1.0e-4f);
    EXPECT_EQ(found.m_joints[0], 1);
    EXPECT_NEAR(found.m_weights[0], 0.75f, 0.01f);
    EXPECT_EQ(found.m_joints[1], 0);
    EXPECT_NEAR(found.m_weights[1], 0.25f, 0.01f);
}

TEST(SolveInfluencesTest, KeepsTheUsualOnesWhenHeldStiffly) {
    JointMoments moments{.m_joints = 2};
    moments.m_moved = {{}, {.translation = {1.0f, 0.0f, 0.0f}}};
    const std::vector<std::uint16_t> candidates{0, 1};
    const std::vector<Vec3> goals{{1.0f, 0.0f, 0.0f}};
    const Influences usual{.m_joints = {0, 1}, .m_weights = {0.6f, 0.4f}};
    const Influences found = solveInfluences({}, goals, candidates, moments, usual, 1000.0f);
    EXPECT_NEAR(found.m_weights[0], 0.6f, 1.0e-3f);
    EXPECT_EQ(found.m_joints[0], 0);
}

TEST(SolveInfluencesTest, GetsByWithAsManyJointsAsItMayHave) {
    JointMoments moments{.m_joints = 3, .m_moved = std::vector<Transform>(6)};
    moments.m_moved[3].translation = {1.0f, 0.0f, 0.0f};
    moments.m_moved[4].translation = {0.0f, 1.0f, 0.0f};
    const std::vector<std::uint16_t> candidates{0, 1, 2};
    const std::vector<Vec3> goals{{}, {0.45f, 0.45f, 0.0f}};
    const Influences usual{.m_joints = {0, 1, 2}, .m_weights = {0.45f, 0.45f, 0.1f}};
    const Influences found = solveInfluences({}, goals, candidates, moments, usual, 1.0e-4f, 2);
    EXPECT_NEAR(found.m_weights[0], 0.5f, 0.01f);
    EXPECT_NEAR(found.m_weights[1], 0.5f, 0.01f);
    EXPECT_EQ(found.m_weights[2], 0.0f);
}

TEST(SolveInfluencesTest, GivesUpTheJointThatMattersLeast) {
    JointMoments moments{.m_joints = 3, .m_moved = std::vector<Transform>(3)};
    moments.m_moved[1].translation = {0.001f, 0.0f, 0.0f};
    moments.m_moved[2].translation = {0.0f, 1.0f, 0.0f};
    const Influences usual{.m_joints = {0, 1, 2}, .m_weights = {0.6f, 0.3f, 0.1f}};
    const std::vector<Vec3> goals{carried(usual, {}, moments, 0)};
    const Influences found = solveInfluences({}, goals, std::vector<std::uint16_t>{0, 1, 2}, moments, usual, 0.001f, 2);
    EXPECT_NEAR(carried(found, {}, moments, 0).y, 0.1f, 0.001f);
}

TEST(MixedTest, SharesWhatBothHave) {
    const Influences first{.m_joints = {3, 5}, .m_weights = {0.75f, 0.25f}};
    const Influences second{.m_joints = {5, 8}, .m_weights = {0.5f, 0.5f}};
    const Influences found = mixed(first, second, 0.5f);
    EXPECT_FLOAT_EQ(std::accumulate(found.m_weights.begin(), found.m_weights.end(), 0.0f), 1.0f);
    EXPECT_EQ(found.m_joints[2], 8);
    EXPECT_FLOAT_EQ(found.m_weights[0], 0.375f);
    EXPECT_FLOAT_EQ(found.m_weights[1], 0.375f);
    EXPECT_FLOAT_EQ(found.m_weights[2], 0.25f);
}

TEST(SimplifiedTest, StaysAsItIsWhenNothingHasToGo) {
    const JointMoments moments{.m_joints = 2, .m_moved = std::vector<Transform>(2)};
    const std::vector<std::uint16_t> heirs{0, 1};
    const Influences found = simplified({.m_joints = {1, 0}, .m_weights = {0.7f, 0.3f}}, {}, moments, heirs, 2);
    EXPECT_EQ(found.m_joints[0], 1);
    EXPECT_FLOAT_EQ(found.m_weights[0], 0.7f);
}

TEST(SimplifiedTest, MovesLikeBeforeWithoutTheJointThatWentAway) {
    JointMoments moments{.m_joints = 3, .m_moved = std::vector<Transform>(6)};
    moments.m_moved[4].translation = {1.0f, 0.0f, 0.0f};
    moments.m_moved[5].translation = {0.5f, 0.0f, 0.0f};
    const std::vector<std::uint16_t> heirs{0, 1, 0};
    const Influences whole{.m_joints = {2, 1, 0}, .m_weights = {0.8f, 0.1f, 0.1f}};
    const Influences found = simplified(whole, {}, moments, heirs, 2);
    const Vec3 place = carried(found, {}, moments, 1);
    EXPECT_NEAR(place.x, 0.5f, 0.02f);
    EXPECT_TRUE(std::ranges::none_of(found.m_joints, [](std::uint16_t joint) { return joint == 2; }));
}

TEST(HandedOverTest, AddsUpWhatAJointInherits) {
    const std::vector<std::uint16_t> heirs{0, 1, 0};
    const Influences found = handedOver({.m_joints = {2, 1, 0}, .m_weights = {0.4f, 0.35f, 0.25f}}, heirs);
    EXPECT_EQ(found.m_joints[0], 0);
    EXPECT_FLOAT_EQ(found.m_weights[0], 0.65f);
    EXPECT_FLOAT_EQ(found.m_weights[1], 0.35f);
    EXPECT_EQ(found.m_weights[2], 0.0f);
}

TEST(OrderedTest, PutsTheGreatestFirstAndMakesThemWhole) {
    const Influences found = ordered({.m_joints = {4, 7, 9}, .m_weights = {0.5f, 1.5f, 0.0001f}});
    EXPECT_EQ(found.m_joints[0], 7);
    EXPECT_FLOAT_EQ(found.m_weights[0], 0.75f);
    EXPECT_FLOAT_EQ(std::accumulate(found.m_weights.begin(), found.m_weights.end(), 0.0f), 1.0f);
    EXPECT_EQ(found.m_weights[2], 0.0f);
    EXPECT_FLOAT_EQ(ordered({.m_joints = {5}}).m_weights[0], 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Export
