#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Surface {

/// A surface of a dressed mesh whose parts hanging free of the body sway on guide chains, such as hair.
struct SwaySurface {
    /// The surface, as `SurfacedMesh::m_vertexSurfaces` numbers it.
    std::uint32_t m_surface = 0;
    /// Names the chains' bones: `<name>_guide<chain>_<link>`.
    std::string m_name;
    /// The stiffness of its chains, in [0, 1].
    float m_stiffness = 0.0f;
    /// How quickly its chains lose speed, in [0, 1]; none for the engine's default.
    std::optional<float> m_damping;
    /// The share of gravity that pulls its chains, in [0, 1]; none for all of it.
    std::optional<float> m_gravity;
    /// How quickly the wind carries its chains along, per second; none for the caller's default.
    std::optional<float> m_drag;
    /// The most guide chains it hangs.
    std::uint32_t m_guides = 16;
};

/// A chain of bones hung from the bone a swaying surface follows, one bone after another from `m_root` on.
struct SwayChain {
    /// The chain's first bone, a child of the followed bone where the hair leaves the body; it keeps its place and
    /// turns towards the bones below.
    std::uint32_t m_root = 0;
    /// The bones of the chain, the root included; each after the first is the child of the one before.
    std::uint32_t m_bones = 0;
    float m_stiffness = 0.0f;
    std::optional<float> m_damping;
    std::optional<float> m_gravity;
    std::optional<float> m_drag;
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

/// Hangs guide chains in the rest pose for each of `surfaces` in `mesh`, whose vertices belong to the surfaces of
/// `vertexSurfaces` (skin is `SKIN_SURFACE`) and whose swaying surfaces' triangles are `indices`, and moves the skin
/// weights of their free vertices onto them.
///
/// A surface follows the bone that carries most of its skin weight. Its vertices within 1.5 cm of a skin vertex that
/// bone carries most rest on the body and stay as they are; every other vertex hangs free, as far from the body as the
/// shortest way to a resting vertex over the surface's triangles, where vertices at one position count as one. A
/// vertex that no such way reaches, as on a strand card that touches nothing, takes the way of a nearby vertex that one
/// does reach (the nearest within about 4 cm when there is one), plus its distance from it. Where each vertex's way
/// leaves the body, its departure, decides its chain: the departures are gathered into up to `m_guides` groups, seeded
/// far apart, each departure then moved to the nearest group's centre eight times over, and each centre finally moved
/// to the nearest departure. A group whose vertices hang at least 1.5 cm gets a chain from its centre out toward its
/// farthest vertex, in four to six links of about 4 cm, each bone at the vertex nearest the middle of the group's
/// vertices within half a link of its distance (the last bone, of those in the last half link), so that every bone lies
/// on the hair. A free vertex is shared between the chains of the two groups whose centres lie nearest its departure,
/// by the inverse squares of those distances, and between the two bones of its link by its distance; a chain's root
/// passes its share on to the followed bone, so the root carries no skin. The vertex fades from its own weights to the
/// chains' over its first centimetre from the body, and the share of a group without a chain stays with its own
/// weights. The new bones turn like the followed bone and follow their parents; all but each root are skin joints.
///
/// Colliders keep the chains off the body: a ball around the skin that the followed bone carries most and a capsule on
/// each of its two nearest ancestors from the ancestor's joint to the joint of its child towards the followed bone,
/// each as large as the median distance of the skin its bone carries most, but no closer than 90% of the distance to
/// the nearest chain bone below a root, and left out when that leaves less than 1 cm or the bone carries no skin.
[[nodiscard]] SwayRig addSwayChains(
    Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::span<const std::uint32_t> indices,
    std::span<const SwaySurface> surfaces);

}  // namespace MakersDozen::Tools::Surface
