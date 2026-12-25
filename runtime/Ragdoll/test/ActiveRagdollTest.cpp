#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Core/Quat.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"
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
constexpr float CLOSE = 1.0e-3f;

[[nodiscard]] float distance(const Vec3& a, const Vec3& b) {
    const Vec3 d = a - b;
    return std::sqrt((d.x * d.x) + (d.y * d.y) + (d.z * d.z));
}

[[nodiscard]] float speed(const Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId body) {
    const Vec3 v = world.linearVelocity(body).value();
    return std::sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
}

[[nodiscard]] std::vector<Transform> worldOf(const Testing::TestFigure& figure, const std::vector<Transform>& pose) {
    std::vector<Transform> world;
    Junk::Animation::worldTransforms(figure.m_rig, pose, {}, world);
    return world;
}

class ActiveRagdollTest : public ::testing::Test {
protected:
    [[nodiscard]] std::unique_ptr<ActiveRagdoll> make(PartMode mode, const Transform& place = {}) {
        RagdollSettings settings;
        settings.m_mode = mode;
        return ActiveRagdoll::create(
            *m_world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, place, settings);
    }

    void run(ActiveRagdoll& ragdoll, const std::vector<Transform>& pose, float seconds, const Transform& place = {}) {
        for (float time = 0.0f; time < seconds; time += STEP) {
            ragdoll.drive(pose, place, STEP);
            ASSERT_TRUE(m_world->step(STEP));
        }
    }

    Testing::TestFigure m_figure = Testing::testFigure();
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world = Testing::worldWithFloor();
};

TEST_F(ActiveRagdollTest, CreatesOneBodyPerPartAtItsAnchorKeepingTheTotalMass) {
    const std::uint32_t before = m_world->bodyCount();
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::LIMP);
    ASSERT_NE(ragdoll, nullptr);
    ASSERT_EQ(ragdoll->partCount(), 5u);
    EXPECT_EQ(m_world->bodyCount(), before + 5u);
    EXPECT_NEAR(ragdoll->mass(), Testing::FIGURE_MASS, CLOSE);
    EXPECT_NEAR(ragdoll->rootHeight(), 1.0f, CLOSE);
    const std::vector<Vec3> anchors = {
        {0.0f, 1.0f, 0.0f}, {0.0f, 1.15f, 0.0f}, {0.0f, 1.6f, 0.0f}, {0.1f, 0.9f, 0.0f}, {0.1f, 0.48f, 0.0f}};
    float bodyMass = 0.0f;
    for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
        bodyMass += m_world->mass(ragdoll->body(part)).value();
        EXPECT_LT(distance(ragdoll->partTransform(part).translation, anchors[part]), CLOSE) << part;
        EXPECT_EQ(ragdoll->partOf(ragdoll->body(part)), std::optional<std::uint32_t>{part});
        EXPECT_EQ(m_world->layer(ragdoll->body(part)), std::optional<std::uint8_t>{1});
    }
    EXPECT_NEAR(bodyMass, Testing::FIGURE_MASS, CLOSE);
    for (std::uint32_t part = 1; part < ragdoll->partCount(); ++part) {
        const float parentMass = m_world->mass(ragdoll->body(*ragdoll->parent(part))).value();
        const float ratio = m_world->mass(ragdoll->body(part)).value() / parentMass;
        EXPECT_GT(ratio, 0.8f - CLOSE) << part;
        EXPECT_LT(ratio, 1.2f + CLOSE) << part;
    }
    EXPECT_EQ(ragdoll->node(SHIN), 5u);
    EXPECT_EQ(ragdoll->parent(SHIN), std::optional<std::uint32_t>{Testing::THIGH});
    EXPECT_FALSE(ragdoll->parent(PELVIS));
    EXPECT_FALSE(ragdoll->partOf(Junk::Physics::BodyId{0}));
}

TEST_F(ActiveRagdollTest, LeavesTheWorldWhenDestroyed) {
    const std::uint32_t before = m_world->bodyCount();
    make(PartMode::LIMP).reset();
    EXPECT_EQ(m_world->bodyCount(), before);
    ASSERT_TRUE(m_world->step(STEP));
    const Junk::Physics::QueryFilter ragdollLayer{.m_layers = Junk::Physics::LayerMask{1u} << 1u};
    EXPECT_FALSE(m_world->castRay(Vec3{0.0f, 3.0f, 0.0f}, Vec3{0.0f, -3.0f, 0.0f}, ragdollLayer));
    const auto ball = Junk::Physics::Shape::sphere(0.5f);
    ASSERT_TRUE(ball);
    EXPECT_TRUE(m_world->overlap(ball.value(), Vec3{0.0f, 1.0f, 0.0f}, Quat{}, ragdollLayer).empty());
}

TEST_F(ActiveRagdollTest, RefusesADescriptionThatDoesNotFitItsRig) {
    Testing::TestFigure figure = m_figure;
    figure.m_rest.pop_back();
    EXPECT_EQ(ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}), nullptr);
    figure = m_figure;
    figure.m_description.m_parts[SHIN].m_node = 9;
    EXPECT_EQ(ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}), nullptr);
    figure = m_figure;
    figure.m_description.m_parts[CHEST].m_joint.reset();
    EXPECT_EQ(ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}), nullptr);
    figure = m_figure;
    figure.m_description.m_parts.clear();
    EXPECT_EQ(ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}), nullptr);
    const Transform scaled{.scale = {2.0f, 2.0f, 2.0f}};
    EXPECT_EQ(
        ActiveRagdoll::create(*m_world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, scaled), nullptr);
}

TEST_F(ActiveRagdollTest, AnimatedPartsAreKinematicAndFollowThePose) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::ANIMATED);
    ASSERT_NE(ragdoll, nullptr);
    EXPECT_EQ(m_world->motionType(ragdoll->body(HEAD)), Junk::Physics::MotionType::KINEMATIC);
    std::vector<Transform> pose = m_figure.m_rest;
    pose[2].rotation = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 0.5f);
    const Transform place{.translation = {0.5f, 0.0f, -0.25f}};
    run(*ragdoll, pose, 0.5f, place);
    std::vector<Transform> expected;
    Junk::Animation::worldTransforms(m_figure.m_rig, pose, std::vector<Transform>(pose.size(), place), expected);
    for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
        const Transform actual = ragdoll->partTransform(part);
        EXPECT_LT(distance(actual.translation, expected[ragdoll->node(part)].translation), CLOSE) << part;
        EXPECT_GT(std::abs(Junk::Core::dot(actual.rotation, expected[ragdoll->node(part)].rotation)), 1.0f - CLOSE)
            << part;
    }
}

TEST_F(ActiveRagdollTest, ALimpRagdollFallsAndComesToRestOnTheFloor) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::LIMP);
    ASSERT_NE(ragdoll, nullptr);
    EXPECT_EQ(m_world->motionType(ragdoll->body(HEAD)), Junk::Physics::MotionType::DYNAMIC);
    run(*ragdoll, m_figure.m_rest, 4.0f);
    for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
        const float height = ragdoll->partTransform(part).translation.y;
        EXPECT_LT(height, 0.5f) << part;
        EXPECT_GT(height, 0.0f) << part;
        EXPECT_LT(speed(*m_world, ragdoll->body(part)), 0.1f) << part;
    }
}

TEST_F(ActiveRagdollTest, AHingeTurnsOnlyAroundItsAxis) {
    Testing::TestFigure figure = m_figure;
    Character::RagdollJointComponent& knee = *figure.m_description.m_parts[SHIN].m_joint;
    knee.m_planeHalfCone = 0.6f;
    knee.m_normalHalfCone = 0.5f;
    RagdollSettings settings;
    settings.m_mode = PartMode::LIMP;
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}, settings);
    ASSERT_NE(ragdoll, nullptr);
    const Vec3 foot = ragdoll->partTransform(SHIN).translation + Vec3{0.0f, -0.35f, 0.0f};
    ASSERT_TRUE(m_world->addImpulseAt(ragdoll->body(SHIN), Vec3{5.0f, 0.0f, 3.0f}, foot));
    const Vec3 side = ragdoll->partTransform(SHIN).translation + Vec3{0.1f, 0.0f, 0.0f};
    ASSERT_TRUE(m_world->addImpulseAt(ragdoll->body(SHIN), Vec3{0.0f, 0.0f, -6.0f}, side));
    run(*ragdoll, figure.m_rest, 0.5f);
    const Quat bend =
        Junk::Core::conjugate(ragdoll->partTransform(THIGH).rotation) * ragdoll->partTransform(SHIN).rotation;
    EXPECT_LT(std::abs(bend.y), 0.05f);
    EXPECT_LT(std::abs(bend.z), 0.05f);
}

TEST_F(ActiveRagdollTest, ASwingIsLimitedAroundTheMiddleOfItsCone) {
    constexpr float MIDDLE = -1.0f;
    constexpr float HALF_CONE = 0.6f;
    Testing::TestFigure figure = m_figure;
    Character::RagdollJointComponent& hip = *figure.m_description.m_parts[THIGH].m_joint;
    const Quat middle = Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, MIDDLE);
    hip.m_swingCenter = Junk::Core::Vec4{middle.x, middle.y, middle.z, middle.w};
    hip.m_planeAxis = Vec3{0.0f, 0.0f, 1.0f};
    hip.m_planeHalfCone = HALF_CONE;
    const auto hipAngleAfterPosing = [&](float angle) {
        const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
        world->setGravity(Vec3{});
        RagdollSettings settings;
        settings.m_mode = PartMode::POWERED;
        const std::unique_ptr<ActiveRagdoll> ragdoll =
            ActiveRagdoll::create(*world, figure.m_description, figure.m_rig, figure.m_rest, {}, settings);
        ragdoll->setMode(PELVIS, PartMode::ANIMATED);
        std::vector<Transform> pose = figure.m_rest;
        pose[4].rotation = Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, angle);
        for (int frame = 0; frame < 120; ++frame) {
            ragdoll->drive(pose, {}, STEP);
            EXPECT_TRUE(world->step(STEP));
        }
        const Quat turn =
            Junk::Core::conjugate(ragdoll->partTransform(PELVIS).rotation) * ragdoll->partTransform(THIGH).rotation;
        return 2.0f * std::atan2(turn.x, turn.w);
    };
    EXPECT_NEAR(hipAngleAfterPosing(-1.4f), -1.4f, 0.05f);
    EXPECT_NEAR(hipAngleAfterPosing(-2.2f), MIDDLE - HALF_CONE, 0.05f);
    EXPECT_NEAR(hipAngleAfterPosing(0.5f), MIDDLE + HALF_CONE, 0.05f);
}

TEST_F(ActiveRagdollTest, PartsStartInTheRestPoseWhateverTheMiddleOfTheirCone) {
    Testing::TestFigure figure = m_figure;
    const Quat middle = Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, -1.0f);
    figure.m_description.m_parts[THIGH].m_joint->m_swingCenter =
        Junk::Core::Vec4{middle.x, middle.y, middle.z, middle.w};
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*m_world, figure.m_description, figure.m_rig, figure.m_rest, {}, {});
    ASSERT_NE(ragdoll, nullptr);
    const std::vector<Transform> rest = worldOf(figure, figure.m_rest);
    EXPECT_LT(distance(ragdoll->partTransform(THIGH).translation, rest[4].translation), CLOSE);
    EXPECT_NEAR(std::abs(Junk::Core::dot(ragdoll->partTransform(THIGH).rotation, rest[4].rotation)), 1.0f, CLOSE);
}

TEST_F(ActiveRagdollTest, PartsNextToEachOtherNeverCollide) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::LIMP);
    ASSERT_NE(ragdoll, nullptr);
    std::uint32_t floorContacts = 0;
    for (int frame = 0; frame < 180; ++frame) {
        ragdoll->drive(m_figure.m_rest, {}, STEP);
        ASSERT_TRUE(m_world->step(STEP));
        for (const Junk::Physics::ContactEvent& event : m_world->contactEvents()) {
            const std::optional<std::uint32_t> a = ragdoll->partOf(event.m_bodyA);
            const std::optional<std::uint32_t> b = ragdoll->partOf(event.m_bodyB);
            if (!a || !b) {
                floorContacts += event.m_type == Junk::Physics::ContactEventType::ADDED ? 1u : 0u;
                continue;
            }
            EXPECT_NE(ragdoll->parent(*a), b);
            EXPECT_NE(ragdoll->parent(*b), a);
        }
    }
    EXPECT_GT(floorContacts, 0u);
}

TEST_F(ActiveRagdollTest, PoweredJointsHoldThePoseBetterThanLimpOnes) {
    const Transform sideways{
        .translation = {0.0f, 3.0f, 0.0f}, .rotation = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 1.5708f)};
    std::vector<Transform> target;
    Junk::Animation::worldTransforms(
        m_figure.m_rig, m_figure.m_rest, std::vector<Transform>(m_figure.m_rest.size(), sideways), target);
    const auto headDrift = [&](PartMode mode, float strength) {
        const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
        RagdollSettings settings;
        settings.m_mode = mode;
        const std::unique_ptr<ActiveRagdoll> ragdoll =
            ActiveRagdoll::create(*world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, sideways, settings);
        ragdoll->setMode(PELVIS, PartMode::ANIMATED);
        for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
            ragdoll->setStrength(part, strength);
        }
        for (int frame = 0; frame < 60; ++frame) {
            ragdoll->drive(m_figure.m_rest, sideways, STEP);
            EXPECT_TRUE(world->step(STEP));
        }
        return distance(ragdoll->partTransform(HEAD).translation, target[3].translation);
    };
    const float limp = headDrift(PartMode::LIMP, 1.0f);
    const float powered = headDrift(PartMode::POWERED, 1.0f);
    const float weak = headDrift(PartMode::POWERED, 0.0f);
    EXPECT_GT(limp, 0.2f);
    EXPECT_LT(powered, 0.5f * limp);
    EXPECT_GT(weak, 2.0f * powered);
}

TEST_F(ActiveRagdollTest, LimpJointsResistTurningByTheirFriction) {
    const Transform sideways{
        .translation = {0.0f, 3.0f, 0.0f}, .rotation = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 1.5708f)};
    std::vector<Transform> target;
    Junk::Animation::worldTransforms(
        m_figure.m_rig, m_figure.m_rest, std::vector<Transform>(m_figure.m_rest.size(), sideways), target);
    const auto headDrift = [&](float friction) {
        const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
        RagdollSettings settings;
        settings.m_mode = PartMode::LIMP;
        settings.m_limpFriction = friction;
        const std::unique_ptr<ActiveRagdoll> ragdoll =
            ActiveRagdoll::create(*world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, sideways, settings);
        ragdoll->setMode(PELVIS, PartMode::ANIMATED);
        for (int frame = 0; frame < 60; ++frame) {
            ragdoll->drive(m_figure.m_rest, sideways, STEP);
            EXPECT_TRUE(world->step(STEP));
        }
        return distance(ragdoll->partTransform(HEAD).translation, target[3].translation);
    };
    EXPECT_LT(headDrift(2.0f), 0.5f * headDrift(0.0f));
}

TEST_F(ActiveRagdollTest, APoweredPartTurnedLimpLetsGo) {
    const Transform sideways{
        .translation = {0.0f, 3.0f, 0.0f}, .rotation = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 1.5708f)};
    std::vector<Transform> target;
    Junk::Animation::worldTransforms(
        m_figure.m_rig, m_figure.m_rest, std::vector<Transform>(m_figure.m_rest.size(), sideways), target);
    const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
    RagdollSettings settings;
    settings.m_mode = PartMode::POWERED;
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, sideways, settings);
    ASSERT_NE(ragdoll, nullptr);
    ragdoll->setMode(PELVIS, PartMode::ANIMATED);
    const auto runFor = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame) {
            ragdoll->drive(m_figure.m_rest, sideways, STEP);
            ASSERT_TRUE(world->step(STEP));
        }
    };
    runFor(60);
    const float powered = distance(ragdoll->partTransform(HEAD).translation, target[3].translation);
    ragdoll->setMode(CHEST, PartMode::LIMP);
    ragdoll->setMode(HEAD, PartMode::LIMP);
    runFor(60);
    const float limp = distance(ragdoll->partTransform(HEAD).translation, target[3].translation);
    EXPECT_GT(limp, 0.2f);
    EXPECT_GT(limp, 2.0f * powered);
}

TEST_F(ActiveRagdollTest, PoweredPartsTurnTowardsAPosedTarget) {
    const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
    world->setGravity(Vec3{});
    RagdollSettings settings;
    settings.m_mode = PartMode::POWERED;
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, {}, settings);
    ASSERT_NE(ragdoll, nullptr);
    ragdoll->setMode(PELVIS, PartMode::ANIMATED);
    std::vector<Transform> pose = m_figure.m_rest;
    pose[2].rotation = Quat::fromAxisAngle(Vec3{0.0f, 0.0f, 1.0f}, 0.3f);
    for (int frame = 0; frame < 60; ++frame) {
        ragdoll->drive(pose, {}, STEP);
        ASSERT_TRUE(world->step(STEP));
    }
    const std::vector<Transform> expected = worldOf(m_figure, pose);
    EXPECT_GT(std::abs(Junk::Core::dot(ragdoll->partTransform(CHEST).rotation, expected[2].rotation)), 0.999f);
}

TEST_F(ActiveRagdollTest, AMotorsLoadIsTheShareOfItsTorqueThatHoldsTheLimbUp) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::ANIMATED);
    ASSERT_NE(ragdoll, nullptr);
    for (const std::uint32_t part : {THIGH, SHIN}) {
        ragdoll->setMode(part, PartMode::POWERED);
    }
    std::vector<Transform> pose = m_figure.m_rest;
    pose[m_figure.m_description.m_parts[THIGH].m_node].rotation =
        Junk::Core::Quat::fromAxisAngle(Vec3{1.0f, 0.0f, 0.0f}, -0.5f);
    run(*ragdoll, pose, 3.0f);
    const float hip = ragdoll->partTransform(THIGH).translation.z;
    float torque = 0.0f;
    for (const std::uint32_t part : {THIGH, SHIN}) {
        const Transform body = ragdoll->partTransform(part);
        const Vec3 center =
            body.translation + Junk::Core::rotate(body.rotation, m_figure.m_description.m_parts[part].m_body.m_center);
        torque += 9.81f * m_world->mass(ragdoll->body(part)).value() * (center.z - hip);
    }
    const float whole = m_figure.m_description.m_parts[THIGH].m_joint->m_motorTorque;
    ASSERT_GT(torque, 0.05f * whole);
    EXPECT_NEAR(ragdoll->motorLoad(THIGH, STEP), torque / whole, 0.02f * torque / whole);

    ragdoll->setStrength(THIGH, 0.5f * torque / whole);
    run(*ragdoll, pose, 0.1f);
    EXPECT_NEAR(ragdoll->motorLoad(THIGH, STEP), 1.0f, CLOSE) << "too weak to hold the limb";
    ragdoll->setMode(THIGH, PartMode::LIMP);
    EXPECT_EQ(ragdoll->motorLoad(THIGH, STEP), 0.0f);
    EXPECT_EQ(ragdoll->motorLoad(PELVIS, STEP), 0.0f);
}

TEST_F(ActiveRagdollTest, APoweredRootIsSteeredTowardsItsTarget) {
    const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
    world->setGravity(Vec3{});
    RagdollSettings settings;
    settings.m_mode = PartMode::POWERED;
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*world, m_figure.m_description, m_figure.m_rig, m_figure.m_rest, {}, settings);
    ASSERT_NE(ragdoll, nullptr);
    const Transform place{
        .translation = {0.3f, 0.0f, 0.0f}, .rotation = Quat::fromAxisAngle(Vec3{0.0f, 1.0f, 0.0f}, 0.5f)};
    for (int frame = 0; frame < 60; ++frame) {
        ragdoll->drive(m_figure.m_rest, place, STEP);
        ASSERT_TRUE(world->step(STEP));
    }
    std::vector<Transform> expected;
    Junk::Animation::worldTransforms(
        m_figure.m_rig, m_figure.m_rest, std::vector<Transform>(m_figure.m_rest.size(), place), expected);
    const Transform root = ragdoll->partTransform(PELVIS);
    EXPECT_LT(distance(root.translation, expected[1].translation), 0.02f);
    EXPECT_GT(std::abs(Junk::Core::dot(root.rotation, expected[1].rotation)), 0.999f);
}

TEST_F(ActiveRagdollTest, StrengthStaysBetweenZeroAndOne) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::POWERED);
    EXPECT_EQ(ragdoll->strength(CHEST), 1.0f);
    ragdoll->setStrength(CHEST, 3.0f);
    EXPECT_EQ(ragdoll->strength(CHEST), 1.0f);
    ragdoll->setStrength(CHEST, -1.0f);
    EXPECT_EQ(ragdoll->strength(CHEST), 0.0f);
    ragdoll->setStrength(CHEST, 0.25f);
    EXPECT_EQ(ragdoll->strength(CHEST), 0.25f);
}

TEST_F(ActiveRagdollTest, BlendPoseMovesEachAnchorItsWeightOfTheWayToItsBody) {
    const std::unique_ptr<ActiveRagdoll> ragdoll = make(PartMode::LIMP);
    run(*ragdoll, m_figure.m_rest, 0.4f);
    const std::vector<Transform> animated = worldOf(m_figure, m_figure.m_rest);

    std::vector<Transform> pose = m_figure.m_rest;
    ragdoll->blendPose(pose, {}, std::vector<float>(5, 0.0f));
    for (std::size_t node = 0; node < pose.size(); ++node) {
        EXPECT_LT(distance(pose[node].translation, m_figure.m_rest[node].translation), CLOSE) << node;
    }

    pose = m_figure.m_rest;
    ragdoll->blendPose(pose, {}, std::vector<float>(5, 1.0f));
    std::vector<Transform> blended = worldOf(m_figure, pose);
    EXPECT_LT(distance(pose[0].translation, m_figure.m_rest[0].translation), CLOSE);
    for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
        const Transform body = ragdoll->partTransform(part);
        EXPECT_LT(distance(blended[ragdoll->node(part)].translation, body.translation), CLOSE) << part;
        EXPECT_GT(std::abs(Junk::Core::dot(blended[ragdoll->node(part)].rotation, body.rotation)), 1.0f - CLOSE);
    }

    pose = m_figure.m_rest;
    std::vector<float> weights(5, 0.0f);
    weights[HEAD] = 0.5f;
    ragdoll->blendPose(pose, {}, weights);
    blended = worldOf(m_figure, pose);
    const Vec3 halfway = (animated[3].translation + ragdoll->partTransform(HEAD).translation) * 0.5f;
    EXPECT_LT(distance(blended[3].translation, halfway), CLOSE);
    EXPECT_LT(distance(blended[2].translation, animated[2].translation), CLOSE);
}

}  // namespace
}  // namespace MakersDozen::Ragdoll
