#pragma once

#include <memory>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"
#include "MakersDozen/Character/RagdollDescription.h"

namespace MakersDozen::Ragdoll::Testing {

/// A small upright figure: a root node at the origin, a pelvis one metre up, a chest and a head above it and a leg
/// below it, with a pelvis box and four jointed bodies weighing 47 kg in all.
struct TestFigure {
    Junk::Animation::Rig m_rig{};
    Junk::Animation::Pose m_rest{};
    Character::RagdollDescription m_description{};
};

inline constexpr std::uint32_t PELVIS = 0;
inline constexpr std::uint32_t CHEST = 1;
inline constexpr std::uint32_t HEAD = 2;
inline constexpr std::uint32_t THIGH = 3;
inline constexpr std::uint32_t SHIN = 4;
inline constexpr float FIGURE_MASS = 47.0f;

[[nodiscard]] inline Character::RagdollPart capsulePart(
    std::uint32_t node,
    std::uint32_t parent,
    Junk::Core::Vec3 center,
    float radius,
    float halfHeight,
    float mass) {
    Character::RagdollPart part;
    part.m_node = node;
    part.m_parent = parent;
    part.m_body.m_center = center;
    part.m_body.m_radius = radius;
    part.m_body.m_halfHeight = halfHeight;
    part.m_body.m_mass = mass;
    return part;
}

[[nodiscard]] inline Character::RagdollJointComponent swingTwist(Junk::Core::Vec3 axis, float torque) {
    Character::RagdollJointComponent joint;
    joint.m_axis = axis;
    joint.m_planeAxis = Junk::Core::Vec3{1.0f, 0.0f, 0.0f};
    joint.m_minAngle = -0.4f;
    joint.m_maxAngle = 0.4f;
    joint.m_planeHalfCone = 0.6f;
    joint.m_normalHalfCone = 0.5f;
    joint.m_motorTorque = torque;
    return joint;
}

[[nodiscard]] inline TestFigure testFigure() {
    TestFigure figure;
    const std::uint32_t none = Junk::Assets::NO_INDEX;
    figure.m_rig.m_parents = {none, 0, 1, 2, 1, 4};
    figure.m_rest = {
        Junk::Core::Transform{},
        Junk::Core::Transform{.translation = {0.0f, 1.0f, 0.0f}},
        Junk::Core::Transform{.translation = {0.0f, 0.15f, 0.0f}},
        Junk::Core::Transform{.translation = {0.0f, 0.45f, 0.0f}},
        Junk::Core::Transform{.translation = {0.1f, -0.1f, 0.0f}},
        Junk::Core::Transform{.translation = {0.0f, -0.42f, 0.0f}},
    };
    Character::RagdollPart pelvis;
    pelvis.m_node = 1;
    pelvis.m_body.m_shape = Character::BodyShape::BOX;
    pelvis.m_body.m_halfExtents = Junk::Core::Vec3{0.15f, 0.08f, 0.1f};
    pelvis.m_body.m_mass = 10.0f;
    Character::RagdollPart chest = capsulePart(2, PELVIS, {0.0f, 0.2f, 0.0f}, 0.12f, 0.1f, 20.0f);
    chest.m_joint = swingTwist({0.0f, 1.0f, 0.0f}, 300.0f);
    Character::RagdollPart head = capsulePart(3, CHEST, {0.0f, 0.12f, 0.0f}, 0.1f, 0.0f, 5.0f);
    head.m_joint = swingTwist({0.0f, 1.0f, 0.0f}, 60.0f);
    Character::RagdollPart thigh = capsulePart(4, PELVIS, {0.0f, -0.21f, 0.0f}, 0.07f, 0.13f, 8.0f);
    thigh.m_joint = swingTwist({0.0f, -1.0f, 0.0f}, 300.0f);
    Character::RagdollPart shin = capsulePart(5, THIGH, {0.0f, -0.2f, 0.0f}, 0.05f, 0.14f, 4.0f);
    Character::RagdollJointComponent knee;
    knee.m_kind = Character::JointKind::HINGE;
    knee.m_axis = Junk::Core::Vec3{1.0f, 0.0f, 0.0f};
    knee.m_planeAxis = Junk::Core::Vec3{0.0f, 0.0f, 1.0f};
    knee.m_minAngle = -2.4f;
    knee.m_maxAngle = 0.0f;
    knee.m_motorTorque = 200.0f;
    shin.m_joint = knee;
    figure.m_description.m_parts = {pelvis, chest, head, thigh, shin};
    return figure;
}

/// A world with a static floor whose top is at height 0, on collision layer 0.
[[nodiscard]] inline std::unique_ptr<Junk::Physics::PhysicsWorld> worldWithFloor() {
    std::unique_ptr<Junk::Physics::PhysicsWorld> world = Junk::Physics::PhysicsWorld::create();
    Junk::Physics::BodyDesc floor;
    floor.m_shape = Junk::Physics::Shape::box(Junk::Core::Vec3{20.0f, 0.5f, 20.0f}).value();
    floor.m_motion = Junk::Physics::MotionType::STATIC;
    floor.m_position = Junk::Core::Vec3{0.0f, -0.5f, 0.0f};
    floor.m_friction = 0.8f;
    static_cast<void>(world->createBody(floor));
    return world;
}

}  // namespace MakersDozen::Ragdoll::Testing
