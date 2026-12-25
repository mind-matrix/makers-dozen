#pragma once

#include "MakersDozen/Tools/Cli/Commands.h"

namespace MakersDozen::Tools::Cli {

/// Runs `md motion generate`: makes the clips of each request and writes them and a report beside it. A build without
/// the motion model refuses.
[[nodiscard]] CommandOutcome runGenerate(const Command& command);

/// Runs `md motion fetch-model`: downloads a published model into the cache folder. A build without the motion model
/// refuses.
[[nodiscard]] CommandOutcome runFetchModel(const Command& command);

}  // namespace MakersDozen::Tools::Cli
