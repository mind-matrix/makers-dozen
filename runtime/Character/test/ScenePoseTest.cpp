#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/ScenePose.h"

namespace MakersDozen::Character {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

TEST(ScenePoseTest, WritesAndReadsBackLocalTransforms) {
    const auto scene = Junk::Render::SceneGraph::create(4);
    const Junk::Render::Entity root = scene->createEntity().value();
    const Junk::Render::Entity child = scene->createEntity({}, root).value();
    const std::vector<Junk::Render::Entity> entities{root, child};
    std::vector<Transform> pose(2);
    pose[0].translation = Vec3{1.0f, 2.0f, 3.0f};
    pose[1].translation = Vec3{0.0f, 0.5f, 0.0f};
    ASSERT_TRUE(writeLocalPose(*scene, entities, pose));
    EXPECT_EQ(scene->localTransform(child)->translation, (Vec3{0.0f, 0.5f, 0.0f}));

    std::vector<Transform> read(2);
    ASSERT_TRUE(readLocalPose(*scene, entities, read));
    EXPECT_EQ(read, pose);
}

TEST(ScenePoseTest, RefusesMismatchedSizesAndDeadEntities) {
    const auto scene = Junk::Render::SceneGraph::create(4);
    const Junk::Render::Entity first = scene->createEntity().value();
    const Junk::Render::Entity second = scene->createEntity().value();
    std::vector<Transform> pose(1);
    pose[0].translation = Vec3{9.0f, 0.0f, 0.0f};
    const std::vector<Junk::Render::Entity> two{first, second};
    EXPECT_FALSE(writeLocalPose(*scene, two, pose));
    EXPECT_FALSE(readLocalPose(*scene, two, pose));
    scene->destroyEntity(second);
    std::vector<Transform> both(2, pose[0]);
    EXPECT_FALSE(writeLocalPose(*scene, two, both));
    EXPECT_EQ(scene->localTransform(first)->translation, (Vec3{}));
    EXPECT_FALSE(readLocalPose(*scene, two, both));
    EXPECT_EQ(both[0].translation, (Vec3{9.0f, 0.0f, 0.0f}));
}

}  // namespace
}  // namespace MakersDozen::Character
