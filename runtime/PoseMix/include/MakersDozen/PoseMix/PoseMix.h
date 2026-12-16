#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Core/Transform.h"

namespace MakersDozen::PoseMix {

/// One weight per rig node: `weight` for `node` and every node below it, 0 for the rest. Empty when `node` is not a
/// node of `rig` or `rig` is not valid.
[[nodiscard]] std::vector<float> subtreeMask(const Junk::Animation::Rig& rig, std::uint32_t node, float weight = 1.0f);

/// Blends `layer` over `pose` node by node: each local transform moves `mask[node]` of the way from `pose` to
/// `layer` (see `Junk::Animation::blendTransforms`), so a mask from `subtreeMask` plays an arm's clip over a walk.
/// Returns `false`, changing nothing, unless the three spans have the same size.
bool blendMasked(
    std::span<Junk::Core::Transform> pose,
    std::span<const Junk::Core::Transform> layer,
    std::span<const float> mask);

/// Adds to `pose` how far `additive` moves from `reference`, node by node and scaled by `mask[node]`: the rotation
/// from the reference's to the additive's turns the pose's rotation after it, the translation difference is added
/// and the scale is multiplied by the ratio. A breathing or flinch clip sampled with its own first frame as the
/// reference adds its motion to whatever the character is doing. Returns `false`, changing nothing, unless the four
/// spans have the same size.
bool applyAdditive(
    std::span<Junk::Core::Transform> pose,
    std::span<const Junk::Core::Transform> additive,
    std::span<const Junk::Core::Transform> reference,
    std::span<const float> mask);

}  // namespace MakersDozen::PoseMix
