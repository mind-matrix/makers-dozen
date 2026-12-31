#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/Bearing.h"

namespace MakersDozen::Roaming {
namespace {

using Creator::Testing::bodySpace;
using Junk::Core::Transform;
using Junk::Core::Vec3;

/// How the joint `name` is turned in `pose`, seen from the hips.
Junk::Core::Quat turnOf(const std::vector<Transform>& pose, std::string_view name) {
    Junk::Core::Quat turn{};
    for (int joint = static_cast<int>(*bodySpace().findJoint(name)); joint >= 0;
         joint = bodySpace().jointParents()[static_cast<std::size_t>(joint)]) {
        turn = pose[static_cast<std::size_t>(joint)].rotation * turn;
    }
    return turn;
}

std::vector<Transform> carried(const Bearing& bearing) {
    std::vector<Transform> pose(bodySpace().jointParents().size());
    Carriage::create(bodySpace()).value().apply(bearing, pose);
    return pose;
}

TEST(BearingTest, IsThatOfTheRecordingsForSomeoneYoungAndSlim) {
    const Bearing bearing = bearingOf({});
    EXPECT_FLOAT_EQ(bearing.m_walks, 1.0f);
    EXPECT_FLOAT_EQ(bearing.m_runs, 1.0f);
    EXPECT_FLOAT_EQ(bearing.m_stoop, 0.0f);
    EXPECT_FLOAT_EQ(bearing.m_straddle, 0.0f);
}

TEST(BearingTest, SlowsAndBendsWithAge) {
    Bearing younger = bearingOf({.m_ageYears = 55.0f});
    for (const float age : {65.0f, 75.0f, 85.0f}) {
        const Bearing older = bearingOf({.m_ageYears = age});
        EXPECT_LT(older.m_walks, younger.m_walks);
        EXPECT_LT(older.m_runs, younger.m_runs);
        EXPECT_GT(older.m_stoop, younger.m_stoop);
        younger = older;
    }
}

TEST(BearingTest, SlowsAndWidensWithWeight) {
    const Bearing heavy = bearingOf({.m_weight = 1.0f});
    EXPECT_LT(heavy.m_walks, 1.0f);
    EXPECT_LT(heavy.m_runs, heavy.m_walks);
    EXPECT_GT(heavy.m_straddle, 0.0f);
}

TEST(CarriageTest, BendsTheBackForwardAndKeepsTheFaceUp) {
    const std::vector<Transform> pose = carried({.m_stoop = 0.3f});
    EXPECT_NEAR(rotate(turnOf(pose, "spine01"), {0.0f, 1.0f, 0.0f}).z, std::sin(0.3f), 0.001f);
    const Vec3 face = rotate(turnOf(pose, "head"), {0.0f, 0.0f, 1.0f});
    EXPECT_LT(face.y, 0.0f);
    EXPECT_GT(face.y, -0.1f);
}

TEST(CarriageTest, HoldsTheLegsApartAndTheFeetFlat) {
    const std::vector<Transform> pose = carried({.m_straddle = 0.05f});
    EXPECT_GT(rotate(turnOf(pose, "lowerleg02.L"), {0.0f, -1.0f, 0.0f}).x, 0.04f);
    EXPECT_LT(rotate(turnOf(pose, "lowerleg02.R"), {0.0f, -1.0f, 0.0f}).x, -0.04f);
    for (const std::string_view foot : {"foot.L", "foot.R"}) {
        EXPECT_NEAR(rotate(turnOf(pose, foot), {0.0f, 1.0f, 0.0f}).y, 1.0f, 1.0e-5f) << foot;
    }
}

}  // namespace
}  // namespace MakersDozen::Roaming
