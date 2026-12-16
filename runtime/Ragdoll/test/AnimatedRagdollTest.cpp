#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Mat4.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "MakersDozen/Ragdoll/AnimatedRagdoll.h"
#include "MakersDozen/Ragdoll/ReactionController.h"
#include "RagdollTestRig.h"

namespace MakersDozen::Ragdoll {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;
using Junk::Render::Entity;
using Junk::Render::SceneGraph;
using Junk::SceneAnimation::SceneAnimator;
using Testing::PELVIS;

constexpr float STEP = 1.0f / 60.0f;
constexpr float TOLERANCE = 1e-3f;
constexpr std::uint32_t PELVIS_NODE = 1;
constexpr std::uint32_t SCENE_CAPACITY = 16;

[[nodiscard]] Vec3 worldPosition(SceneGraph& scene, Entity entity) {
    static_cast<void>(scene.updateWorldMatrices());
    const Junk::Core::Mat4 world = *scene.worldMatrix(entity);
    return Vec3{world.columns[3].x, world.columns[3].y, world.columns[3].z};
}

void expectNear(const Vec3& actual, const Vec3& expected) {
    EXPECT_NEAR(actual.x, expected.x, TOLERANCE);
    EXPECT_NEAR(actual.y, expected.y, TOLERANCE);
    EXPECT_NEAR(actual.z, expected.z, TOLERANCE);
}

/// The test figure's nodes as entities under a place entity, with its ragdoll on a floor, its reaction controller and
/// a scene animator over its rest pose.
class AnimatedRagdollTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_scene = SceneGraph::create(SCENE_CAPACITY);
        ASSERT_NE(m_scene, nullptr);
        m_place = *m_scene->createEntity();
        for (std::size_t node = 0; node < m_figure.m_rig.m_parents.size(); ++node) {
            const std::uint32_t parent = m_figure.m_rig.m_parents[node];
            const Entity holder = parent == Junk::Assets::NO_INDEX ? m_place : m_nodes[parent];
            m_nodes.push_back(*m_scene->createEntity(m_figure.m_rest[node], holder));
        }
        m_world = Testing::worldWithFloor();
        m_ragdoll = ActiveRagdoll::create(*m_world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, {});
        ASSERT_NE(m_ragdoll, nullptr);
        m_controller = ReactionController::create(*m_ragdoll);
        ASSERT_NE(m_controller, nullptr);
        Junk::Animation::AnimationLibrary library;
        library.m_rig = m_figure.m_rig;
        library.m_restPose = m_figure.m_rest;
        m_animator = SceneAnimator::create(library, m_nodes);
        ASSERT_NE(m_animator, nullptr);
    }

    void TearDown() override {
        m_joined.reset();
    }

    void join() {
        m_joined = AnimatedRagdoll::create(*m_animator, *m_controller);
        ASSERT_NE(m_joined, nullptr);
    }

    void frame() {
        m_joined->beforeStep(STEP);
        ASSERT_TRUE(m_world->step(STEP));
        m_joined->afterStep(STEP);
        ASSERT_TRUE(m_animator->update(*m_scene, STEP));
    }

    bool runUntil(RagdollState state, float seconds) {
        for (float time = 0.0f; time < seconds; time += STEP) {
            frame();
            if (m_controller->state() == state) {
                return true;
            }
        }
        return false;
    }

    Testing::TestFigure m_figure = Testing::testFigure();
    std::unique_ptr<SceneGraph> m_scene;
    Entity m_place{};
    std::vector<Entity> m_nodes;
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<ActiveRagdoll> m_ragdoll;
    std::unique_ptr<ReactionController> m_controller;
    std::unique_ptr<SceneAnimator> m_animator;
    std::unique_ptr<AnimatedRagdoll> m_joined;
};

TEST_F(AnimatedRagdollTest, HasNoPoseToFollowBeforeTheAnimatorPosesTheCharacter) {
    join();
    EXPECT_FALSE(m_joined->hasPose());
    EXPECT_TRUE(m_joined->animatedPose().empty());
}

TEST_F(AnimatedRagdollTest, AnimatedPartsFollowTheEntityTheRigHangsFrom) {
    join();
    ASSERT_TRUE(m_scene->setLocalTransform(m_place, Transform{.translation{2.0f, 0.0f, -1.0f}}));
    ASSERT_TRUE(m_animator->update(*m_scene, STEP));
    EXPECT_TRUE(m_joined->hasPose());
    expectNear(m_joined->place().translation, Vec3{2.0f, 0.0f, -1.0f});
    for (int index = 0; index < 3; ++index) {
        frame();
    }
    EXPECT_EQ(m_controller->state(), RagdollState::ANIMATED);
    expectNear(m_ragdoll->partTransform(PELVIS).translation, Vec3{2.0f, 1.0f, -1.0f});
    expectNear(worldPosition(*m_scene, m_nodes[PELVIS_NODE]), Vec3{2.0f, 1.0f, -1.0f});
}

TEST_F(AnimatedRagdollTest, AFallenBodyIsBlendedIntoTheSceneButNotIntoTheAnimatedPose) {
    join();
    ASSERT_TRUE(m_animator->update(*m_scene, STEP));
    m_controller->fall();
    ASSERT_TRUE(runUntil(RagdollState::FALLEN, 5.0f));
    const Vec3 body = m_ragdoll->partTransform(PELVIS).translation;
    EXPECT_LT(body.y, 0.5f);
    expectNear(worldPosition(*m_scene, m_nodes[PELVIS_NODE]), body);
    expectNear(m_joined->animatedPose()[PELVIS_NODE].translation, m_figure.m_rest[PELVIS_NODE].translation);
}

TEST_F(AnimatedRagdollTest, OnceDestroyedTheBodiesNoLongerReachTheScene) {
    join();
    ASSERT_TRUE(m_animator->update(*m_scene, STEP));
    m_joined.reset();
    m_controller->fall();
    for (int index = 0; index < 60; ++index) {
        m_controller->beforeStep(m_figure.m_rest, {}, STEP);
        ASSERT_TRUE(m_world->step(STEP));
        m_controller->afterStep(STEP);
        ASSERT_TRUE(m_animator->update(*m_scene, STEP));
    }
    EXPECT_LT(m_ragdoll->partTransform(PELVIS).translation.y, 0.9f);
    expectNear(worldPosition(*m_scene, m_nodes[PELVIS_NODE]), Vec3{0.0f, 1.0f, 0.0f});
}

TEST_F(AnimatedRagdollTest, RefusesAnAnimatorWhoseRigLacksTheRagdollsAnchors) {
    Junk::Animation::AnimationLibrary library;
    library.m_rig.m_parents = {Junk::Assets::NO_INDEX, 0};
    library.m_restPose = {Transform{}, Transform{}};
    std::unique_ptr<SceneAnimator> small = SceneAnimator::create(library, {m_nodes[0], m_nodes[1]});
    ASSERT_NE(small, nullptr);
    EXPECT_EQ(AnimatedRagdoll::create(*small, *m_controller), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Ragdoll
