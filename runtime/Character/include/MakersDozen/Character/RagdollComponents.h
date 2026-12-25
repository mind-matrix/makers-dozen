#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"

namespace MakersDozen::Character {

/// The component type name of `RagdollBodyComponent`, as md writes it on a character's bone nodes.
inline constexpr std::string_view RAGDOLL_BODY_TYPE = "md.RagdollBody";

/// The component type name of `RagdollJointComponent`.
inline constexpr std::string_view RAGDOLL_JOINT_TYPE = "md.RagdollJoint";

/// The shape of a ragdoll body, written `capsule` or `box`.
enum class BodyShape : std::uint8_t {
    /// A capsule along the shape's local Y axis.
    CAPSULE,
    /// A box along the shape's local axes.
    BOX,
};

/// How a ragdoll joint turns, written `swingTwist` or `hinge`.
enum class JointKind : std::uint8_t {
    /// Swings inside an elliptic cone around a twist axis and twists around it.
    SWING_TWIST,
    /// Turns around one axis only.
    HINGE,
};

/// One rigid body of a character's ragdoll, on the node of the bone it moves (its anchor). Positions and directions
/// are in that bone's rest frame, in metres.
struct RagdollBodyComponent {
    /// The body's name, unique within the character.
    std::string m_name{};
    /// The parent body's name; empty for the root body.
    std::string m_parent{};
    BodyShape m_shape = BodyShape::CAPSULE;
    Junk::Core::Vec3 m_center{};
    /// The shape's orientation as a unit quaternion in x, y, z, w.
    Junk::Core::Vec4 m_rotation{0.0f, 0.0f, 0.0f, 1.0f};
    /// The radius and the half length of the cylinder part of a capsule.
    float m_radius = 0.0f;
    float m_halfHeight = 0.0f;
    /// The half extents of a box.
    Junk::Core::Vec3 m_halfExtents{};
    /// The body's mass in kilograms.
    float m_mass = 0.0f;
};

/// The joint between a ragdoll body and its parent body, on the body's anchor node and placed at that node's origin.
/// Axes are in the anchor bone's rest frame and angles in radians.
struct RagdollJointComponent {
    JointKind m_kind = JointKind::SWING_TWIST;
    /// The twist axis of a swing-twist joint, or a hinge's axis.
    Junk::Core::Vec3 m_axis{1.0f, 0.0f, 0.0f};
    /// Perpendicular to `m_axis`: spans the plane a swing is measured in with it, or the direction a hinge measures
    /// from.
    Junk::Core::Vec3 m_planeAxis{0.0f, 1.0f, 0.0f};
    /// The twist range, or the hinge's range from the rest pose.
    float m_minAngle = 0.0f;
    float m_maxAngle = 0.0f;
    /// The turn from the rest pose to the middle of a swing-twist joint's cone, as a unit quaternion in x, y, z, w.
    Junk::Core::Vec4 m_swingCenter{0.0f, 0.0f, 0.0f, 1.0f};
    /// How far `m_axis` swings from the middle within the plane, towards `m_planeAxis`, and out of it.
    float m_planeHalfCone = 0.0f;
    float m_normalHalfCone = 0.0f;
    /// The most torque the joint's motor applies, in newton metres.
    float m_motorTorque = 0.0f;
};

/// Registers `RagdollBodyComponent` and `RagdollJointComponent` with `registry` under their type names, every field a
/// property named as md writes it (`name`, `parent`, `shape`, `center`, `rotation`, `radius`, `halfHeight`,
/// `halfExtents`, `mass`; `kind`, `axis`, `planeAxis`, `minAngle`, `maxAngle`, `swingCenter`, `planeHalfCone`,
/// `normalHalfCone`, `motorTorque`). The `shape` and `kind` properties refuse text other than their names. Returns
/// `false` when either type cannot be registered, such as when one already is.
bool registerRagdollComponents(Junk::Components::ComponentRegistry& registry);

}  // namespace MakersDozen::Character
