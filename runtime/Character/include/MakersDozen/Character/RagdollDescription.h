#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Result.h"
#include "Junk/Render/Entity.h"
#include "MakersDozen/Character/RagdollComponents.h"

namespace MakersDozen::Character {

/// Why a character's ragdoll components do not describe a ragdoll.
enum class RagdollErrorCode : std::uint8_t {
    /// No node carries a body.
    NO_BODIES,
    /// No body, or more than one, has no parent.
    ROOT_COUNT,
    /// Two bodies share a name.
    DUPLICATE_NAME,
    /// A body names a parent no body has, or one whose node is not above its own in the rig.
    BAD_PARENT,
    /// A body other than the root has no joint.
    MISSING_JOINT,
    /// A body's mass or size is not positive and finite.
    BAD_BODY,
};

/// A refusal, with a sentence naming the body at fault.
struct RagdollError {
    RagdollErrorCode m_code = RagdollErrorCode::NO_BODIES;
    std::string m_message{};
};

/// One body of a ragdoll and the rig node it moves.
struct RagdollPart {
    /// The anchor node, as a rig node index.
    std::uint32_t m_node = 0;
    /// The parent part, as an index into `RagdollDescription::m_parts`; absent for the root.
    std::optional<std::uint32_t> m_parent{};
    RagdollBodyComponent m_body{};
    /// The joint to the parent part; absent for the root.
    std::optional<RagdollJointComponent> m_joint{};
};

/// A character's ragdoll as its components describe it: parts in rig node order, so each parent comes before its
/// children, the root first.
struct RagdollDescription {
    std::vector<RagdollPart> m_parts{};
};

/// Reads the ragdoll whose bodies and joints `registry` holds on `nodeEntities`, one entity per node of `rig` in node
/// order (as `Junk::Render::PackSceneInstance::m_nodes` and `Junk::Animation::readAnimationLibrary` agree on).
/// Fails when the components do not form one tree of bodies along the rig, each with a positive, finite mass and size,
/// and a joint on every body but the root.
[[nodiscard]] Junk::Core::Result<RagdollDescription, RagdollError> readRagdoll(
    Junk::Components::ComponentRegistry& registry,
    const Junk::Animation::Rig& rig,
    std::span<const Junk::Render::Entity> nodeEntities);

}  // namespace MakersDozen::Character
