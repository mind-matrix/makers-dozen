#include "MakersDozen/Tools/Cli/CommandLine.h"

#include <utility>

namespace MakersDozen::Tools::Cli {

namespace {

constexpr std::string_view USAGE =
    "usage: md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec.character.json>...\n"
    "       md validate <spec.character.json>...\n"
    "       md --help | --version\n"
    "\n"
    "build     builds each character spec into <dir>/<name>.glb and <dir>/<name>.report.json\n"
    "validate  checks each character spec and reports every problem\n";

using Common::ToolErrorCode;
using Common::ToolResult;

ToolResult<Command> usageError(std::string message) {
    return Common::toolFailure<Command>(ToolErrorCode::INVALID_ARGUMENT, std::move(message));
}

}  // namespace

std::string_view usageText() noexcept {
    return USAGE;
}

ToolResult<Command> parseCommandLine(std::span<const std::string_view> arguments) {
    Command command;
    if (arguments.empty() || arguments[0] == "--help" || arguments[0] == "-h" || arguments[0] == "help") {
        return ToolResult<Command>::success(std::move(command));
    }
    if (arguments[0] == "--version") {
        command.m_kind = CommandKind::VERSION;
        return ToolResult<Command>::success(std::move(command));
    }
    if (arguments[0] == "build") {
        command.m_kind = CommandKind::BUILD;
    } else if (arguments[0] == "validate") {
        command.m_kind = CommandKind::VALIDATE;
    } else {
        return usageError("unknown command " + std::string(arguments[0]));
    }
    for (std::size_t i = 1; i < arguments.size(); ++i) {
        const std::string_view argument = arguments[i];
        std::optional<std::filesystem::path>* target = nullptr;
        if (argument == "--anny") {
            target = &command.m_anny;
        } else if (argument == "--wardrobe") {
            target = &command.m_wardrobe;
        } else if (argument == "--output") {
            target = &command.m_output;
        } else if (argument.starts_with("--")) {
            return usageError("unknown option " + std::string(argument));
        } else {
            command.m_specs.emplace_back(argument);
            continue;
        }
        if (command.m_kind != CommandKind::BUILD) {
            return usageError(std::string(argument) + " is an option of md build");
        }
        if (i + 1 >= arguments.size()) {
            return usageError(std::string(argument) + " needs a value");
        }
        *target = std::filesystem::path(arguments[++i]);
    }
    if (command.m_specs.empty()) {
        return usageError("no spec given");
    }
    if (command.m_kind == CommandKind::BUILD && (!command.m_anny || !command.m_output)) {
        return usageError("md build needs --anny and --output");
    }
    return ToolResult<Command>::success(std::move(command));
}

}  // namespace MakersDozen::Tools::Cli
