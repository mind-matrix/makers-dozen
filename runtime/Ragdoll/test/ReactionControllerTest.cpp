#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"
#include "MakersDozen/Ragdoll/ReactionController.h"
#include "RagdollTestRig.h"

namespace MakersDozen::Ragdoll {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Testing::CHEST;
using Testing::HEAD;
using Testing::PELVIS;
using Testing::SHIN;
using Testing::THIGH;

constexpr float STEP = 1.0f / 60.0f;

class ReactionControllerTest : public ::testing::Test {
protected:
    void build(const Transform& place = {}, bool floor = true) {
        m_place = place;
        m_controller.reset();
        m_ragdoll.reset();
        m_world = floor ? Testing::worldWithFloor() : Junk::Physics::PhysicsWorld::create();
        m_ragdoll = ActiveRagdoll::create(
            *m_world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, m_place, RagdollSettings{});
        ASSERT_NE(m_ragdoll, nullptr);
        m_controller = ReactionController::create(*m_ragdoll);
        ASSERT_NE(m_controller, nullptr);
    }

    void frame() {
        std::vector<Transform> pose = m_figure.m_rest;
        m_controller->beforeStep(pose, m_place, STEP);
        ASSERT_TRUE(m_world->step(STEP));
        m_controller->afterStep(STEP);
        m_controller->apply(pose, m_place);
    }

    void run(float seconds) {
        for (float time = 0.0f; time < seconds; time += STEP) {
            frame();
        }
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
    Transform m_place{};
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<ActiveRagdoll> m_ragdoll;
    std::unique_ptr<ReactionController> m_controller;
};

TEST_F(ReactionControllerTest, StandingOnTheFloorUntouchedStaysAnimated) {
    build();
    run(1.0f);
    EXPECT_EQ(m_controller->state(), RagdollState::ANIMATED);
    for (const float weight : m_controller->weights()) {
        EXPECT_EQ(weight, 0.0f);
    }
    EXPECT_EQ(m_world->motionType(m_ragdoll->body(HEAD)), Junk::Physics::MotionType::KINEMATIC);
}

TEST_F(ReactionControllerTest, AThrownBallMakesTheHitPartAndItsAncestorsReactThenRecover) {
    build();
    Junk::Physics::BodyDesc ball;
    ball.m_shape = Junk::Physics::Shape::sphere(0.08f).value();
    ball.m_position = Vec3{-0.6f, 1.62f, 0.0f};
    ball.m_linearVelocity = Vec3{4.0f, 0.0f, 0.0f};
    ball.m_gravityFactor = 0.0f;
    ball.m_mass = 2.0f;
    ball.m_layer = 2;
    ASSERT_TRUE(m_world->createBody(ball));
    ASSERT_TRUE(runUntil(RagdollState::REACTING, 0.5f));
    EXPECT_GT(m_controller->weight(HEAD), 0.0f);
    EXPECT_GT(m_controller->weight(CHEST), 0.0f);
    EXPECT_GT(m_controller->weight(PELVIS), 0.0f);
    EXPECT_EQ(m_controller->weight(THIGH), 0.0f);
    EXPECT_EQ(m_controller->weight(SHIN), 0.0f);
    frame();
    EXPECT_GT(m_world->linearVelocity(m_ragdoll->body(HEAD)).value().x, 0.5f);
    EXPECT_EQ(m_ragdoll->mode(HEAD), PartMode::POWERED);
    EXPECT_LT(m_ragdoll->strength(HEAD), 0.5f);
    EXPECT_EQ(m_ragdoll->mode(SHIN), PartMode::ANIMATED);
    ASSERT_TRUE(runUntil(RagdollState::ANIMATED, 1.0f));
    for (const float weight : m_controller->weights()) {
        EXPECT_EQ(weight, 0.0f);
    }
}

TEST_F(ReactionControllerTest, ABodyLeavingThePartItTouchesIsNoHit) {
    build();
    Junk::Physics::BodyDesc ball;
    ball.m_shape = Junk::Physics::Shape::sphere(0.08f).value();
    ball.m_position = Vec3{0.12f, 1.72f, 0.0f};
    ball.m_linearVelocity = Vec3{6.0f, 0.0f, 0.0f};
    ball.m_gravityFactor = 0.0f;
    ball.m_layer = 2;
    ASSERT_TRUE(m_world->createBody(ball));
    run(0.3f);
    EXPECT_EQ(m_controller->state(), RagdollState::ANIMATED);
}

TEST_F(ReactionControllerTest, HitSpeedDecidesBetweenNothingAReactionAndAFall) {
    build();
    m_controller->hit(HEAD, Vec3{1.0f, 0.0f, 0.0f});
    EXPECT_EQ(m_controller->state(), RagdollState::ANIMATED);
    m_controller->hit(SHIN, Vec3{0.0f, 0.0f, 3.0f});
    EXPECT_EQ(m_controller->state(), RagdollState::REACTING);
    EXPECT_GT(m_controller->weight(SHIN), 0.0f);
    EXPECT_GT(m_controller->weight(THIGH), 0.0f);
    EXPECT_GT(m_controller->weight(PELVIS), 0.0f);
    EXPECT_EQ(m_controller->weight(HEAD), 0.0f);
    m_controller->hit(HEAD, Vec3{7.0f, 0.0f, 0.0f});
    EXPECT_EQ(m_controller->state(), RagdollState::FALLING);
    for (const float weight : m_controller->weights()) {
        EXPECT_EQ(weight, 1.0f);
    }
    m_controller->hit(HEAD, Vec3{3.0f, 0.0f, 0.0f});
    EXPECT_EQ(m_controller->state(), RagdollState::FALLING);
}

TEST_F(ReactionControllerTest, AHitPartTakesOnPartOfTheHitsVelocity) {
    build();
    m_controller->hit(HEAD, Vec3{4.0f, 0.0f, 0.0f});
    frame();
    EXPECT_GT(m_world->linearVelocity(m_ragdoll->body(HEAD)).value().x, 0.5f);
}

TEST_F(ReactionControllerTest, WithNothingUnderItTheCharacterFalls) {
    build({}, false);
    frame();
    EXPECT_EQ(m_controller->state(), RagdollState::FALLING);
    frame();
    EXPECT_EQ(m_ragdoll->mode(PELVIS), PartMode::LIMP);
}

TEST_F(ReactionControllerTest, AToppledRootMakesAReactingCharacterFall) {
    build();
    m_controller->hit(PELVIS, Vec3{3.0f, 0.0f, 0.0f});
    m_world->setAngularVelocity(m_ragdoll->body(PELVIS), Vec3{0.0f, 0.0f, 0.0f});
    frame();
    ASSERT_EQ(m_controller->state(), RagdollState::REACTING);
    const Transform root = m_ragdoll->partTransform(PELVIS);
    const Quat tipped = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 1.3f) * root.rotation;
    ASSERT_TRUE(m_world->setTransform(m_ragdoll->body(PELVIS), root.translation, tipped));
    m_controller->afterStep(STEP);
    EXPECT_EQ(m_controller->state(), RagdollState::FALLING);
}

TEST_F(ReactionControllerTest, AFallComesToRestAndBlendsBackWhenGettingUp) {
    build();
    EXPECT_FALSE(m_controller->getUp(0.5f));
    EXPECT_FALSE(m_controller->restingPlace());
    m_controller->fall();
    ASSERT_TRUE(runUntil(RagdollState::FALLEN, 5.0f));
    const std::optional<Transform> place = m_controller->restingPlace();
    ASSERT_TRUE(place);
    EXPECT_NEAR(place->translation.y, 0.0f, 1.0e-3f);
    EXPECT_FALSE(m_controller->getUp(0.0f));
    ASSERT_TRUE(m_controller->getUp(0.5f));
    EXPECT_EQ(m_controller->state(), RagdollState::GETTING_UP);
    run(0.25f);
    EXPECT_EQ(m_ragdoll->mode(HEAD), PartMode::POWERED);
    EXPECT_GT(m_controller->weight(HEAD), 0.0f);
    EXPECT_LT(m_controller->weight(HEAD), 1.0f);
    ASSERT_TRUE(runUntil(RagdollState::ANIMATED, 0.5f));
    for (const float weight : m_controller->weights()) {
        EXPECT_EQ(weight, 0.0f);
    }
}

TEST_F(ReactionControllerTest, TellsFaceUpFromFaceDownAndWhereToStand) {
    const float quarter = std::numbers::pi_v<float> / 2.0f;
    for (const float turn : {-quarter, quarter}) {
        build(Transform{
            .translation = {0.0f, 0.3f, 0.0f}, .rotation = Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, turn)});
        m_controller->fall();
        ASSERT_TRUE(runUntil(RagdollState::FALLEN, 5.0f));
        EXPECT_EQ(m_controller->faceUp(), turn < 0.0f);
        const std::optional<Transform> place = m_controller->restingPlace();
        ASSERT_TRUE(place);
        const Vec3 facing = Junk::Core::rotate(place->rotation, Vec3{0.0f, 0.0f, 1.0f});
        EXPECT_GT(facing.z, 0.9f) << turn;
    }
}

}  // namespace
}  // namespace MakersDozen::Ragdoll
