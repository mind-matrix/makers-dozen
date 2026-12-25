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
    character.m_meshes[0].m_triangles.back() = 4;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesAnInfluenceOfNoJoint) {
    Character character = Testing::flag();
    character.m_meshes[0].m_influences[2].m_joints[0] = 2;
    EXPECT_FALSE(isComplete(character));
}

TEST(ExportSceneTest, RefusesACurveThatLacksNumbers) {
    Character character = Testing::flag();
    character.m_clips[0].m_tracks[0].m_place.m_values.pop_back();
    EXPECT_FALSE(isComplete(character));
}

}  // namespace
}  // namespace MakersDozen::Export
