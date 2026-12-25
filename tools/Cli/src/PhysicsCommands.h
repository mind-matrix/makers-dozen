#pragma once

#include "MakersDozen/Tools/Cli/Commands.h"

namespace MakersDozen::Tools::Cli {

/// Runs `md motion check-physics`: plays each clip through the ragdoll of the character spec and prints what its joints
/// miss, with exit code 1 when a clip is flagged or cannot be read. A build without the runtime libraries refuses.
[[nodiscard]] CommandOutcome runPhysicsCheck(const Command& command);

}  // namespace MakersDozen::Tools::Cli
