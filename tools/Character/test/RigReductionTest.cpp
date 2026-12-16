#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/RigReduction.h"

namespace MakersDozen::Tools::Character {
namespace {

using ::testing::Test;

struct SmallRig {
    std::vector<std::string> labels{"root", "spine05", "toe1-1.L", "toe1-2.L", "eye.L", "head"};
    std::vector<std::int32_t> parents{-1, 0, 1, 2, 1, 1};
};

TEST(RigReductionTest, FullProfileKeepsEveryBone) {
    const SmallRig rig;
    const auto reduction = reduceRig(rig.labels, rig.parents, RigProfile::FULL);
    ASSERT_TRUE(reduction);
    EXPECT_EQ(reduction.value().m_joints, (std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5}));
    EXPECT_EQ(reduction.value().m_jointOfBone, (std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5}));
}

TEST(RigReductionTest, StandardProfileFoldsToesAndEyesIntoTheirNearestKeptAncestor) {
    const SmallRig rig;
    const auto reduction = reduceRig(rig.labels, rig.parents, RigProfile::STANDARD);
    ASSERT_TRUE(reduction);
    EXPECT_EQ(reduction.value().m_joints, (std::vector<std::uint32_t>{0, 1, 5}));
    EXPECT_EQ(reduction.value().m_jointOfBone, (std::vector<std::uint32_t>{0, 1, 1, 1, 1, 2}));
}

TEST(RigReductionTest, LightProfileRefusesARigMissingAKeptBone) {
    const SmallRig rig;
    const auto reduction = reduceRig(rig.labels, rig.parents, RigProfile::LIGHT);
    ASSERT_FALSE(reduction);
    EXPECT_EQ(reduction.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

TEST(RigReductionTest, RefusesAChildBeforeItsParent) {
    const std::vector<std::string> labels{"root", "a", "b"};
    const std::vector<std::int32_t> parents{-1, 2, 0};
    EXPECT_FALSE(reduceRig(labels, parents, RigProfile::FULL));
}

TEST(RigReductionTest, RefusesMismatchedSizes) {
    const std::vector<std::string> twoLabels{"root", "a"};
    const std::vector<std::int32_t> oneParent{-1};
    const std::vector<std::string> oneLabel{"root"};
    const std::vector<std::int32_t> twoParents{-1, 0};

    EXPECT_FALSE(reduceRig(twoLabels, oneParent, RigProfile::FULL));
    EXPECT_FALSE(reduceRig(oneLabel, twoParents, RigProfile::FULL));
}

TEST(RigReductionTest, ParsesProfileNames) {
    EXPECT_EQ(parseRigProfile("standard"), RigProfile::STANDARD);
    EXPECT_EQ(parseRigProfile("light"), RigProfile::LIGHT);
    EXPECT_FALSE(parseRigProfile("medium"));
}

}  // namespace
}  // namespace MakersDozen::Tools::Character
