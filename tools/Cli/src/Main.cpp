#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Cli/CommandLine.h"
#include "MakersDozen/Tools/Cli/Commands.h"

namespace {

void printLines(std::FILE* stream, const std::vector<std::string>& lines) {
    for (const std::string& line : lines) {
        std::fputs(line.c_str(), stream);
        if (line.empty() || line.back() != '\n') {
            std::fputc('\n', stream);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    const std::vector<std::string_view> arguments(argv + 1, argv + argc);
    const auto command = MakersDozen::Tools::Cli::parseCommandLine(arguments);
    if (!command) {
        std::fputs(("md: " + command.error().m_message + "\n").c_str(), stderr);
        std::fputs(MakersDozen::Tools::Cli::usageText().data(), stderr);
        return MakersDozen::Tools::Cli::EXIT_USAGE;
    }
    const MakersDozen::Tools::Cli::CommandOutcome outcome = MakersDozen::Tools::Cli::runCommand(command.value());
    printLines(stdout, outcome.m_output);
    printLines(stderr, outcome.m_errors);
    return outcome.m_exitCode;
}
