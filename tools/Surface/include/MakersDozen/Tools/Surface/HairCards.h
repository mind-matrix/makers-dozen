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
    /// The share of cards, in [0, 1], that lift further away from the hair toward their tips, as stray hairs do.
    double m_strays = 0.0;
    /// How much further than its own lift a stray card's tip floats, as a share of `m_length`.
    double m_strayLift = 0.08;
    /// How many times the hair mesh's normals are averaged with their neighbours' before the cards take them.
    std::uint32_t m_normalSmoothing = 4;
    /// How many times the strands' direction over the hair mesh is averaged with its neighbours' before the cards grow
    /// along it, so that neighbouring cards run the same way.
    std::uint32_t m_flowSmoothing = 4;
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
/// steps along the direction of increasing v on the triangles beneath, which is how hair textures lay their strands
/// out, averaged over the mesh `layout.m_flowSmoothing` times with the directions next to it (turned to agree where a
/// texture is mirrored) and blended where the card lies, so that neighbouring cards run the same way. After each step
/// it is drawn back to the nearest point of the hair mesh, so that it follows the hair's
/// shape. It stops early where that point's texel is less than a quarter opaque or where the step moved it less than
/// half a step, as at the hair's edge, and is dropped if that leaves it no step. Each card floats over the mesh and
/// faces along the hair's smoothed normal there: the area-weighted normals of the triangles around each position
/// (vertices at one position counting as one), averaged `layout.m_normalSmoothing` times with those of the positions
/// next to it and blended where the point lies, so that neighbouring cards face the same way and catch the light alike.
/// Each card narrows from `layout.m_rootWidth` to `layout.m_tipWidth`. A stray card's lift grows by
/// `layout.m_strayLift` times `layout.m_length` times the square of the share of the way to its tip. Roots, lengths,
/// lifts, bands and strays come from `layout.m_seed`, so the same input grows the same cards. Nothing is grown for an
/// empty texture or a layout with no segments.
[[nodiscard]] HairCards growHairCards(
    const Character::CharacterMesh& hair,
    std::span<const std::uint32_t> indices,
    const RgbaImage& texture,
    const HairCardLayout& layout);

/// The tiles `strandCardTiles` draws.
struct StrandTiles {
    /// Grey strands, their alpha how much of each texel they cover.
    RgbaImage m_colour;
    /// Each strand's own highlight shift in red, the same for its whole length and between 0 and 1; 0.5 between
    /// strands. Green and blue are 0.5 and alpha 1.
    RgbaImage m_shift;
};

/// A `length` by `width` tile of strands for the cards `growHairCards` grows: x runs along the strands from their roots
/// at the left to their tips, y across them in `bands` equal bands of `strandsPerBand` strands each. Each strand is
/// about two texels wide, waves a little, reaches between 70% and 100% of the way to the right and thins to nothing
/// over its last third. Its grey brightness lies between 0.7 and 1, and is darkened toward the root, by a fifth at the
/// root and by nothing from 30% of the way on, as the hair above shades it there. Its alpha is how much of each texel
/// it covers, times its own opacity between 0.55 and 1, and fades to nothing toward the edges of its band, so a card's
/// edges vanish. Texels between strands are transparent. A zero size, band count or strand count gives transparent
/// tiles.
[[nodiscard]] StrandTiles strandCardTiles(
    std::uint32_t length,
    std::uint32_t width,
    std::uint32_t bands,
    std::uint32_t strandsPerBand,
    std::uint32_t seed);

}  // namespace MakersDozen::Tools::Surface
