#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairGroom.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// A vertex as `HumanHair.slang` reads it.
struct HairVertex {
    Junk::Core::Vec3 m_position{};
    std::array<std::int8_t, 4> m_tangent{};
    std::array<std::uint8_t, 4> m_shade{};
    std::array<std::uint8_t, 4> m_joints{};
    std::array<std::uint8_t, 4> m_weights{};
};
static_assert(sizeof(HairVertex) == 28);

/// Ribbons for many strands, in the strands' order.
struct HairMesh {
    std::vector<HairVertex> m_vertices{};
    std::vector<std::uint32_t> m_indices{};
    /// The nodes of the guides that move the mesh: joint 0 is the head, joint `k + 1` is `m_nodes[k]`.
    std::vector<std::uint32_t> m_nodes{};
};

/// Guide hairs at rest: every `m_perGuide` points are one guide.
struct GuideHairs {
    std::vector<Junk::Core::Vec3> m_points{};
    std::uint32_t m_perGuide = 0;
};

/// How strands get thinner towards their tips: the width at the tip as a share of the greatest.
struct StrandTaper {
    float m_root = 0.85f;
    float m_tip = 0.35f;
};

/// Ribbons for `strands` that move with the skin they grow from.
[[nodiscard]] HairMesh growOnSkin(
    const Strands& strands,
    std::span<const HairRoot> roots,
    std::span<const JointInfluences> influences,
    const HairShade& shade,
    const StrandTaper& taper);

/// Ribbons for `strands` that move with the joint `head` alone.
[[nodiscard]] HairMesh growOnHead(
    const Strands& strands,
    std::uint8_t head,
    const HairShade& shade,
    const Junk::Core::Vec3& centre,
    const StrandTaper& taper);

/// The guide hairs that swing `strands`: some of the longest strands, spread over the head, or a few of those tied.
[[nodiscard]] GuideHairs chooseGuides(const ScalpGroom& groom);

/// Ribbons for `strands` that move with `guides`, in as many meshes as it takes for each to need few joints.
[[nodiscard]] std::vector<HairMesh> growOnGuides(
    const Strands& strands,
    const GuideHairs& guides,
    const HairShade& shade,
    const Junk::Core::Vec3& centre,
    const StrandTaper& taper);

}  // namespace MakersDozen::Creator
