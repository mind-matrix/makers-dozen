#pragma once

#include <string_view>

namespace MakersDozen::Tools::Character {

/// The text of `data/motion/joint_ranges.json`.
[[nodiscard]] std::string_view jointRangesTable() noexcept;

}  // namespace MakersDozen::Tools::Character
