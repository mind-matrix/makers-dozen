#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/PoseMix/PoseMix.h"

namespace MakersDozen::PoseMix {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float CLOSE = 1.0e-5f;
constexpr std::uint32_t NONE = Junk::Assets::NO_INDEX;

[[nodiscard]] Junk::Animation::Rig armRig() {
    return Junk::Animation::Rig{{NONE, 0, 1, 2, 0, 4}};
}

[[nodiscard]] Quat about(float angle) {
    return Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, angle);
}

[[nodiscard]] float angleOf(const Quat& rotation) {
    return 2.0f * std::atan2(rotation.z, rotation.w);
}

TEST(SubtreeMaskTest, WeighsTheNodeAndEverythingBelowIt) {
    EXPECT_EQ(subtreeMask(armRig(), 1), (std::vector<float>{0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f}));
    EXPECT_EQ(subtreeMask(armRig(), 4, 0.5f), (std::vector<float>{0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f}));
    EXPECT_EQ(subtreeMask(armRig(), 0, 0.25f), std::vector<float>(6, 0.25f));
}

TEST(SubtreeMaskTest, IsEmptyForAMissingNodeOrABadRig) {
    EXPECT_TRUE(subtreeMask(armRig(), 6).empty());
    EXPECT_TRUE(subtreeMask(Junk::Animation::Rig{{NONE, 2, 0}}, 0).empty());
}

TEST(BlendMaskedTest, MovesEachNodeByItsMaskWeight) {
    std::vector<Transform> pose(3, Transform{.translation = {1.0f, 0.0f, 0.0f}});
    const std::vector<Transform> layer(3, Transform{.translation = {3.0f, 0.0f, 0.0f}, .rotation = about(1.0f)});
    ASSERT_TRUE(blendMasked(pose, layer, std::vector<float>{0.0f, 0.5f, 1.0f}));
    EXPECT_NEAR(pose[0].translation.x, 1.0f, CLOSE);
    EXPECT_NEAR(angleOf(pose[0].rotation), 0.0f, CLOSE);
    EXPECT_NEAR(pose[1].translation.x, 2.0f, CLOSE);
    EXPECT_NEAR(angleOf(pose[1].rotation), 0.5f, CLOSE);
    EXPECT_NEAR(pose[2].translation.x, 3.0f, CLOSE);
    EXPECT_NEAR(angleOf(pose[2].rotation), 1.0f, CLOSE);
}

TEST(BlendMaskedTest, RefusesSpansOfDifferentSizes) {
    std::vector<Transform> pose(2, Transform{.translation = {1.0f, 0.0f, 0.0f}});
    const std::vector<Transform> layer(3);
    EXPECT_FALSE(blendMasked(pose, layer, std::vector<float>(2, 1.0f)));
    EXPECT_FALSE(blendMasked(pose, std::span<const Transform>(layer).first(2), std::vector<float>(3, 1.0f)));
    EXPECT_NEAR(pose[0].translation.x, 1.0f, CLOSE);
}

TEST(ApplyAdditiveTest, AddsTheDifferenceFromTheReferenceScaledByTheMask) {
    std::vector<Transform> pose = {
        Transform{.translation = {1.0f, 2.0f, 0.0f}, .rotation = about(0.3f), .scale = {2.0f, 2.0f, 2.0f}},
        Transform{.translation = {1.0f, 2.0f, 0.0f}, .rotation = about(0.3f), .scale = {2.0f, 2.0f, 2.0f}},
        Transform{.translation = {1.0f, 2.0f, 0.0f}, .rotation = about(0.3f), .scale = {2.0f, 2.0f, 2.0f}},
    };
    const std::vector<Transform> reference(
        3, Transform{.translation = {0.0f, 1.0f, 0.0f}, .rotation = about(0.2f), .scale = {1.0f, 1.0f, 1.0f}});
    const std::vector<Transform> additive(
        3, Transform{.translation = {0.0f, 1.5f, 0.0f}, .rotation = about(0.6f), .scale = {1.5f, 1.5f, 1.5f}});
    ASSERT_TRUE(applyAdditive(pose, additive, reference, std::vector<float>{0.0f, 1.0f, 0.5f}));
    EXPECT_NEAR(pose[0].translation.y, 2.0f, CLOSE);
    EXPECT_NEAR(angleOf(pose[0].rotation), 0.3f, CLOSE);
    EXPECT_NEAR(pose[0].scale.x, 2.0f, CLOSE);
    EXPECT_NEAR(pose[1].translation.y, 2.5f, CLOSE);
    EXPECT_NEAR(angleOf(pose[1].rotation), 0.7f, CLOSE);
    EXPECT_NEAR(pose[1].scale.x, 3.0f, CLOSE);
    EXPECT_NEAR(pose[2].translation.y, 2.25f, CLOSE);
    EXPECT_NEAR(angleOf(pose[2].rotation), 0.5f, CLOSE);
    EXPECT_NEAR(pose[2].scale.x, 2.5f, CLOSE);
}

TEST(ApplyAdditiveTest, AReferenceEqualToTheAdditiveChangesNothing) {
    std::vector<Transform> pose(2, Transform{.translation = {1.0f, 2.0f, 3.0f}, .rotation = about(0.4f)});
    const std::vector<Transform> same(2, Transform{.translation = {5.0f, 0.0f, 0.0f}, .rotation = about(1.2f)});
    ASSERT_TRUE(applyAdditive(pose, same, same, std::vector<float>(2, 1.0f)));
    EXPECT_NEAR(pose[1].translation.z, 3.0f, CLOSE);
    EXPECT_NEAR(angleOf(pose[1].rotation), 0.4f, CLOSE);
    EXPECT_FALSE(applyAdditive(pose, same, std::vector<Transform>(3), std::vector<float>(2, 1.0f)));
}

}  // namespace
}  // namespace MakersDozen::PoseMix
