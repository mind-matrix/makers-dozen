#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {

/// How `growHairCards` lays strand cards over a hair mesh. Lengths are in metres.
struct HairCardLayout {
    /// Cards rooted per square metre of the hair mesh where its texture is opaque.
    double m_cardsPerSquareMetre = 10000.0;
    /// The longest card; each card is between 60% and 100% of it.
    double m_length = 0.07;
    double m_rootWidth = 0.006;
    double m_tipWidth = 0.0025;
    std::uint32_t m_segments = 3;
    /// The highest a card floats over the hair mesh; each card floats between a third of it and all of it.
    double m_lift = 0.002;
    /// How many bands of strands `strandCardTile` draws across its tile; each card shows one of them.
    std::uint32_t m_bands = 4;
    std::uint32_t m_seed = 1;
};

/// Strand cards grown over a hair mesh.
struct HairCards {
    /// The cards' vertices and triangles, two triangles per segment. Each vertex has the skin weights of its source
    /// vertex, and coordinates whose u runs from 0 at a card's root to 1 at its tip and whose v spans the card's band.
    Character::CharacterMesh m_mesh;
    /// For each card vertex, the hair mesh vertex nearest to where it was grown.
    std::vector<std::uint32_t> m_sourceVertices;
};

/// Grows flat ribbons of strands over the triangles `indices` of `hair` (a hair mesh whose `texture` cuts it out by its
/// alpha). Roots are scattered over the triangles by area, `layout.m_cardsPerSquareMetre` per square metre, and a root
/// whose texel is less than half opaque grows no card. Each card grows from its root in `layout.m_segments` equal
/// steps along the direction of increasing v on the triangle beneath, which is how hair textures lay their strands
/// out, and after each step it is drawn back to the nearest point of the hair mesh, so that it follows the hair's
/// shape. It stops early where that point's texel is less than a quarter opaque or where the step moved it less than
/// half a step, as at the hair's edge, and is dropped if that leaves it no step. Each card floats over the mesh along
/// the normal of the triangle beneath, faces the same way, and narrows from `layout.m_rootWidth` to
/// `layout.m_tipWidth`. Roots, lengths, lifts and bands come from `layout.m_seed`, so the same input grows the same
/// cards. Nothing is grown for an empty texture or a layout with no segments.
[[nodiscard]] HairCards growHairCards(
    const Character::CharacterMesh& hair,
    std::span<const std::uint32_t> indices,
    const RgbaImage& texture,
    const HairCardLayout& layout);

/// A `length` by `width` tile of strands for the cards `growHairCards` grows: x runs along the strands from their roots
/// at the left to their tips, y across them in `bands` equal bands of `strandsPerBand` strands each. Each strand is
/// about three texels wide, waves a little, reaches between 70% and 100% of the way to the right and thins to nothing
/// over its last third; its grey brightness lies between 0.7 and 1 and its alpha is how much of each texel it covers.
/// Texels between strands are transparent. A zero size, band count or strand count gives a transparent tile.
[[nodiscard]] RgbaImage strandCardTile(
    std::uint32_t length,
    std::uint32_t width,
    std::uint32_t bands,
    std::uint32_t strandsPerBand,
    std::uint32_t seed);

}  // namespace MakersDozen::Tools::Surface
