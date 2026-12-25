#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/CharacterSpec.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Physics {

/// The component type a ragdoll body is written as, on its anchor bone's node.
inline constexpr std::string_view BODY_COMPONENT = "md.RagdollBody";

/// The component type a ragdoll joint is written as, on the node of the anchor bone of the body it joins to its
/// parent.
inline constexpr std::string_view JOINT_COMPONENT = "md.RagdollJoint";

/// The glTF node extra that holds a node's components, as junk-cook reads it.
inline constexpr std::string_view COMPONENTS_EXTRA = "junk.components";

/// The shape of a ragdoll body.
enum class BodyShape : std::uint8_t {
    /// A capsule along the shape's local Y axis.
    CAPSULE,
    /// A box along the shape's local axes.
    BOX,
};

/// How a ragdoll joint turns.
enum class JointKind : std::uint8_t {
    /// Swings inside an elliptic cone around a twist axis and twists around it, like a shoulder or a hip.
    SWING_TWIST,
    /// Turns around one axis only, like a knee or an elbow.
    HINGE,
};

/// The joint between a ragdoll body and its parent body, placed at the origin of the body's anchor bone. Axes are in
/// that bone's rest frame.
struct RagdollJoint {
    JointKind m_kind = JointKind::SWING_TWIST;
    /// The twist axis of a swing-twist joint, pointing from the joint into the body; the hinge axis of a hinge, along
    /// which a positive turn bends the limb.
    Common::Vec3d m_axis{1.0, 0.0, 0.0};
    /// Perpendicular to `m_axis`: spans the plane a swing-twist joint bends in with it, or the direction a hinge
    /// measures its angle from.
    Common::Vec3d m_planeAxis{0.0, 1.0, 0.0};
    /// The twist range of a swing-twist joint, or the hinge's range from the rest pose, in radians.
    double m_minAngle = 0.0;
    double m_maxAngle = 0.0;
    /// The turn from the rest pose, in the anchor bone's rest frame, to the middle of a swing-twist joint's cone.
    Common::Quatd m_swingCenter{};
    /// How far `m_axis` swings from the middle within the plane, towards `m_planeAxis`, in radians.
    double m_planeHalfCone = 0.0;
    /// How far `m_axis` swings from the middle out of the plane, in radians.
    double m_normalHalfCone = 0.0;
    /// The most torque the joint's motor applies to hold a pose, in newton metres.
    double m_motorTorque = 0.0;
};

/// One rigid body of a ragdoll, attached to an anchor bone that moves with it.
struct RagdollBody {
    /// The body's name: `pelvis`, `lowerSpine`, `chest`, `head`, or `upperArm`, `forearm`, `hand`, `thigh`, `shin` or
    /// `foot` with `.L` or `.R`.
    std::string m_name;
    /// The anchor bone, as an index into the skeleton.
    std::uint32_t m_bone = 0;
    /// The parent body, as an index into `Ragdoll::m_bodies`; absent for the root body.
    std::optional<std::uint32_t> m_parent;
    BodyShape m_shape = BodyShape::CAPSULE;
    /// The shape's centre and orientation in the anchor bone's rest frame, in metres.
    Common::Vec3d m_center{};
    Common::Quatd m_rotation{};
    /// The radius and the half length of the cylinder part of a capsule, in metres.
    double m_radius = 0.0;
    double m_halfHeight = 0.0;
    /// The half extents of a box along its local axes, in metres.
    Common::Vec3d m_halfExtents{};
    /// The body's mass in kilograms.
    double m_mass = 0.0;
    /// The joint to the parent body; absent for the root body.
    std::optional<RagdollJoint> m_joint;
};

/// A character's ragdoll: bodies listed parents first, the root body first.
struct Ragdoll {
    std::vector<RagdollBody> m_bodies;
    /// The sum of the bodies' masses, in kilograms.
    double m_mass = 0.0;
};

/// The signed volume `mesh` encloses, in cubic metres: positive for a closed mesh whose triangles wind
/// counter-clockwise seen from outside.
[[nodiscard]] double enclosedVolume(const Character::CharacterMesh& mesh);

/// Fits the ragdoll of `profile` to a character's rest body: `skeleton` in its rest pose and `bodyMesh` skinned to its
/// joints, without clothing. Each bone belongs to the body of its nearest anchor bone, at or above it, and each vertex
/// to the body of the bone of its largest weight. Each body's shape is fitted to its vertices: a capsule along their
/// principal axis, a box along their principal axes for the pelvis and the feet, both spanning a central share of the
/// vertices so stray ones do not inflate them. The mesh's volume at body density gives the total mass, which is shared
/// out by published body-segment fractions. A joint turns as far as the joints between its two anchor bones do together
/// (`Character::JointRanges::builtIn`), less for `ELDERLY` limits (`AUTO` counts as `DEFAULT`): a hinge by their bend,
/// a swing-twist joint by the smallest cone around the middle of their bend and lean that reaches the end of each, and
/// by their twist. Its motor torque comes from a per-region table scaled by the total mass. Fails with
/// `INVALID_ARGUMENT` when an anchor bone is missing, a body has too few vertices to fit, or the mesh encloses no
/// volume.
[[nodiscard]] Common::ToolResult<Ragdoll> fitRagdoll(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& bodyMesh,
    Character::RagdollProfile profile,
    Character::JointLimitStyle limits);

/// The `junk.components` object of the node of `body`'s anchor bone: its `md.RagdollBody` component, and its
/// `md.RagdollJoint` component unless it is the root body. `ragdoll` names the parent body; the root body's `parent`
/// is empty.
[[nodiscard]] nlohmann::json ragdollComponents(const Ragdoll& ragdoll, const RagdollBody& body);

}  // namespace MakersDozen::Tools::Physics
