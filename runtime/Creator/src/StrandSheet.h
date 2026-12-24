#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/RefinedSurface.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// Four half floats.
using HalfTexel = std::array<std::uint16_t, 4>;

/// How many strands one repeat of the ribbon mesh draws; the same as in `HumanHair.slang`.
inline constexpr std::uint32_t STRANDS_PER_REPEAT = 16;

/// The levels of detail of the ribbon mesh: how many halves of the way from a point to the next each of its pieces is
/// long.
inline constexpr std::array<std::uint32_t, 4> RIBBON_LEVELS{1, 2, 4, 8};

/// The half float closest to `value`, which must be finite.
[[nodiscard]] std::uint16_t halfOf(float value) noexcept;

/// Strands as `HumanHair.slang` looks them up: a run of texels per strand, a few that describe it and then one per
/// point. Strands of the head's hair are described by (first guide, second guide, share of the first, random number)
/// and (where it starts to swing, its reach along each guide, stoutness); strands of the skin by their joints, the
/// joints' weights, (root, random number) and (rest of the root, stoutness), as one half float is too coarse for a
/// place on the body. A point holds its place and how much of the surroundings it sees.
struct StrandSheet {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    /// How many strands are in a row, how many texels come before a strand's points, and how many points follow.
    std::uint32_t m_columns = 0;
    std::uint32_t m_header = 0;
    std::uint32_t m_points = 0;
    /// The strands, a multiple of `STRANDS_PER_REPEAT`; those past the hair's own have no width.
    std::uint32_t m_count = 0;
    /// How far, in metres, most strands bend away from the straight pieces of each of `RIBBON_LEVELS`.
    std::array<float, RIBBON_LEVELS.size()> m_sags{};
    std::vector<HalfTexel> m_texels{};
};

/// The sheet of the hair on a head whose middle is `centre`. Points are given from there. Strands that lie so deep in
/// the hair that they cannot be told apart are replaced by half as many that are twice as wide.
[[nodiscard]] StrandSheet layOutScalp(const WornHair& hair, const HairShade& shade, const Junk::Core::Vec3& centre);

/// The sheet of `strands`, which move with the skin they grow from. Points are given from their strand's root.
[[nodiscard]] StrandSheet layOutShort(
    const Strands& strands,
    std::span<const HairRoot> roots,
    std::span<const JointInfluences> influences,
    const HairShade& shade);

}  // namespace MakersDozen::Creator
