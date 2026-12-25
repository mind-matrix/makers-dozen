#pragma once

#include <string_view>

namespace MakersDozen::Tools::Motion {

/// The text of `data/motion/hand_poses.json`.
[[nodiscard]] std::string_view handPosesTable() noexcept;

}  // namespace MakersDozen::Tools::Motion
