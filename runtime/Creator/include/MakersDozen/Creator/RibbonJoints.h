#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// The levels of detail of the ribbons hair is drawn with: how far each may stray from the curve of a strand, in
/// metres. Even the last strays less than hair lies above the scalp, or it would dip under it.
inline constexpr std::array<float, 5> RIBBON_LEVELS{0.0f, 0.0003f, 0.0006f, 0.0014f, 0.003f};

/// Where the straight pieces of a ribbon meet, counted in halves of the way from a point of a strand to the next, for
/// each of `RIBBON_LEVELS`.
using RibbonJoints = std::array<std::vector<std::uint32_t>, RIBBON_LEVELS.size()>;

/// The longest pieces from which most of `strands`, which all have as many points, stray no further than each level
/// allows. Pieces are short where hair bends over the skull and long where it hangs.
[[nodiscard]] RibbonJoints ribbonJoints(const Strands& strands);

/// The point `place` points along `strand`, on the curve `HumanHair.slang` draws through them.
[[nodiscard]] Junk::Core::Vec3 onCurve(std::span<const Junk::Core::Vec3> strand, float place);

}  // namespace MakersDozen::Creator
