#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Character {

/// How many of Anny's bones deform the mesh. Every bone stays in the node hierarchy, so clips and ragdoll profiles
/// address every character by the same names; a reduced profile only folds the weights of dropped bones into their
/// nearest kept ancestor, shrinking the skin.
enum class RigProfile : std::uint8_t {
    /// All 104 bones deform.
    FULL,
    /// Toes fold into the feet, metacarpals into the wrists and eyes into the head: 66 bones.
    STANDARD,
    /// Torso, limbs, neck and head only, without twist bones, fingers or toes: 25 bones.
    LIGHT,
};

/// The profile named `name` (`full`, `standard` or `light`), or `std::nullopt`.
[[nodiscard]] std::optional<RigProfile> parseRigProfile(std::string_view name) noexcept;

/// The name of `profile`.
[[nodiscard]] std::string_view rigProfileName(RigProfile profile) noexcept;

/// The deforming bones of a rig under a profile.
struct RigReduction {
    /// The bones that deform, as skin joints, in rig order.
    std::vector<std::uint32_t> m_joints;
    /// For each bone, the index into `m_joints` its weights go to: its own joint when it is kept, otherwise that of
    /// its nearest kept ancestor.
    std::vector<std::uint32_t> m_jointOfBone;
};

/// Reduces the rig of `labels` and `parents` (each parent before its children, -1 for the root) to `profile`. Fails
/// with `INVALID_ARGUMENT` when the sizes differ, the hierarchy is not parent-first, or a bone the profile keeps is
/// missing.
[[nodiscard]] Common::ToolResult<RigReduction>
reduceRig(std::span<const std::string> labels, std::span<const std::int32_t> parents, RigProfile profile);

}  // namespace MakersDozen::Tools::Character
