#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Surface {

/// A surface of a dressed mesh whose part hanging below the bone it follows sways, such as long hair.
struct SwaySurface {
    /// The surface, as `SurfacedMesh::m_vertexSurfaces` numbers it.
    std::uint32_t m_surface = 0;
    /// Names the chains' bones: `<name>_sway<sector>_<link>`.
    std::string m_name;
    /// The stiffness of its chains, in [0, 1].
    float m_stiffness = 0.0f;
};

/// A chain of bones hung below the bone a swaying surface follows, one bone after another from `m_root` down.
struct SwayChain {
    /// The chain's first bone, a child of the followed bone; it keeps its place and turns towards the bones below.
    std::uint32_t m_root = 0;
    /// The bones of the chain, the root included; each after the first is the child of the one before.
    std::uint32_t m_bones = 0;
    float m_stiffness = 0.0f;
};

/// A ball, where `m_start` equals `m_end`, or a capsule around the segment between them, that moves with `m_bone` and
/// that the chains keep out of. Points are in the bone's rest space.
struct SwayCollider {
    std::uint32_t m_bone = 0;
    Common::Vec3d m_start;
    Common::Vec3d m_end;
    double m_radius = 0.0;
};

/// The chains and colliders `addSwayChains` added.
struct SwayRig {
    std::vector<SwayChain> m_chains;
    std::vector<SwayCollider> m_colliders;
};

/// Hangs spring chains in the rest pose for each of `surfaces` in `mesh`, whose vertices belong to the surfaces of
/// `vertexSurfaces` (skin is `SKIN_SURFACE`), and moves the skin weights of the hanging vertices onto them.
///
/// A surface follows the bone that carries most of its skin weight. Its vertices below that bone's joint hang; they are
/// split into eight sectors around the vertical through the joint, the back in the first, and each sector that hangs
/// at least 2 cm gets a chain from the joint's height down to its lowest vertex, in links of about 4 cm and at most
/// six, through the middle of its vertices at each link's height. A hanging vertex is shared between the chains of the
/// two sectors around it by its angle and between the two bones of its link by its height, and fades from its own
/// weights to the chains' over its first 2 cm below the joint; the share of a sector without a chain stays with its
/// own weights. The new bones turn like the followed bone, follow their parents and are skin joints.
///
/// Colliders keep the chains off the body: a ball around the skin that the followed bone carries most and a capsule on
/// each of its two nearest ancestors from the ancestor's joint to the joint of its child towards the followed bone,
/// each as large as the median distance of the skin its bone carries most, but no closer than 90% of the distance to
/// the nearest chain bone below a root, and left out when that leaves less than 1 cm or the bone carries no skin.
[[nodiscard]] SwayRig addSwayChains(
    Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::span<const SwaySurface> surfaces);

}  // namespace MakersDozen::Tools::Surface
