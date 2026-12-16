#pragma once

#include <string>
#include <vector>

#include "MakersDozen/Tools/Cli/CommandLine.h"

namespace MakersDozen::Tools::Cli {

/// The outcome of running a command: what to print and the process exit code.
struct CommandOutcome {
    /// Lines for standard output.
    std::vector<std::string> m_output;
    /// Lines for standard error.
    std::vector<std::string> m_errors;
    /// 0 on success, 1 when a spec, build, take or dataset check failed, 2 when the command line was wrong.
    int m_exitCode = 0;
};

/// The process exit code of a malformed command line.
inline constexpr int EXIT_USAGE = 2;

/// Runs `command`: validates or builds each spec, or runs an `md motion` command, carrying on past a failing spec or
/// take so that every problem is reported.
[[nodiscard]] CommandOutcome runCommand(const Command& command);

}  // namespace MakersDozen::Tools::Cli
