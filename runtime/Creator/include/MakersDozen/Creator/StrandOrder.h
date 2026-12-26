#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace MakersDozen::Creator {

/// The least share of the hair, at least `share`, that `strandOrder` keeps together: drawn alone, it thins hair evenly.
[[nodiscard]] float evenShare(float share) noexcept;

/// The order in which to draw strands whose own order is random, given how much of its surroundings each sees. Those
/// that see most come first, as they hide the ones behind them before these are shaded, but only among the strands
/// between one even share and the next: the first strands up to an even share are always the first of the hair.
[[nodiscard]] std::vector<std::uint32_t> strandOrder(std::span<const float> seen);

}  // namespace MakersDozen::Creator
