#pragma once

#include <cstdint>
#include <optional>

namespace MakersDozen::Tools::MotionModel {

/// The bytes of memory programs can still take without swapping; absent where the system does not say.
[[nodiscard]] std::optional<std::uint64_t> freeMemory();

}  // namespace MakersDozen::Tools::MotionModel
