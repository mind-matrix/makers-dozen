#pragma once

#include "MakersDozen/Tools/Cli/Commands.h"

namespace MakersDozen::Tools::Cli {

/// The largest distance a pinned foot may slide during one contact for `md motion check` to pass, in metres.
inline constexpr double MAXIMUM_FOOT_DRIFT = 0.01;

/// Runs one of the `md motion` commands.
[[nodiscard]] CommandOutcome runMotionCommand(const Command& command);

}  // namespace MakersDozen::Tools::Cli
