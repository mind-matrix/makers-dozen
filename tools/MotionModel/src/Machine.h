#pragma once

#include <cstdint>
#include <optional>

namespace MakersDozen::Tools::MotionModel {

/// The bytes of memory programs can still take without swapping; absent where the system does not say.
[[nodiscard]] std::optional<std::uint64_t> freeMemory();

/// The most bytes of memory this program has held at once; absent where the system does not say.
[[nodiscard]] std::optional<std::uint64_t> peakMemory();

/// How many cores other programs leave free, going by the load of the last minute; at least one, and every core where
/// the system does not say.
[[nodiscard]] std::uint32_t freeCores();

}  // namespace MakersDozen::Tools::MotionModel
