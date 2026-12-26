#include <gtest/gtest.h>

#include "TestCharacter.h"

namespace MakersDozen::Export {
namespace {

TEST(ExportSceneTest, AcceptsAWholeCharacter) {
    EXPECT_TRUE(isComplete(Testing::flag()));
}

TEST(ExportSceneTest, RefusesAJointThatComesBeforeItsParent) {
    Character character = Testing::flag();
    character.m_joints[0].m_parent = 1;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesAPictureThatIsNotThere) {
    Character character = Testing::flag();
    character.m_materials[1].m_normals = 1;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesATriangleWithoutItsCorner) {
    Character character = Testing::flag();
    character.m_levels[0].m_meshes[0].m_triangles.back() = 4;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesAnInfluenceOfNoJoint) {
    Character character = Testing::flag();
    character.m_levels[0].m_meshes[0].m_influences[2].m_joints[0] = 2;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesACharacterWithoutALevel) {
    Character character = Testing::flag();
    character.m_levels.clear();
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesStrandsWithoutAnEnd) {
    Character character = Testing::flag();
    character.m_strands.m_starts.pop_back();
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, DropsJointsThatMoveNothing) {
    Character character = Testing::flag();
    character.m_joints.insert(
        character.m_joints.begin() + 1, {.m_name = "idle", .m_parent = 0, .m_kind = JointKind::MUSCLE});
    character.m_joints.push_back({.m_name = "hand", .m_parent = 2});
    const auto shift = [](std::vector<Influences>& influences) {
        for (Influences& point : influences) {
            for (std::uint16_t& joint : point.m_joints) {
                joint = joint == 1 ? 2 : joint;
            }
        }
    };
    shift(character.m_levels[0].m_meshes[0].m_influences);
    shift(character.m_strands.m_influences);
    for (Clip& clip : character.m_clips) {
        clip.m_tracks[0].m_joint = 2;
        clip.m_tracks.push_back({.m_joint = 1});
    }

    dropIdleJoints(character);

    ASSERT_EQ(character.m_joints.size(), 3u);
    EXPECT_EQ(character.m_joints[1].m_name, "cloth");
    EXPECT_EQ(character.m_joints[2].m_name, "hand");
    EXPECT_EQ(character.m_joints[2].m_parent, 1u);
    EXPECT_EQ(character.m_levels[0].m_meshes[0].m_influences[1].m_joints[0], 1);
    EXPECT_EQ(character.m_strands.m_influences[0].m_joints[0], 1);
    ASSERT_EQ(character.m_clips[0].m_tracks.size(), 1u);
    EXPECT_EQ(character.m_clips[0].m_tracks[0].m_joint, 1u);
    EXPECT_TRUE(isComplete(character));
}

TEST(ExportSceneTest, RefusesACurveThatLacksNumbers) {
    Character character = Testing::flag();
    character.m_clips[0].m_tracks[0].m_place.m_values.pop_back();
    EXPECT_FALSE(isComplete(character));
}

}  // namespace
}  // namespace MakersDozen::Export
