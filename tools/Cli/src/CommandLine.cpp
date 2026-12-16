#include "MakersDozen/Tools/Cli/CommandLine.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <utility>

namespace MakersDozen::Tools::Cli {

namespace {

constexpr std::string_view USAGE =
    "usage: md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] <spec.character.json>...\n"
    "       md validate <spec.character.json>...\n"
    "       md motion bones <take.bvh | subject.asf>\n"
    "       md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>]\n"
    "                         <take.bvh | take.amc>...\n"
    "       md motion captions --dataset <dir>\n"
    "       md motion check --anny <model.mdanny> --dataset <dir>\n"
    "       md --help | --version\n"
    "\n"
    "build            builds each character spec into <dir>/<name>.glb and <dir>/<name>.report.json\n"
    "validate         checks each character spec and reports every problem\n"
    "motion bones     lists a take's joints, to write a source's bone map from\n"
    "motion prepare   retargets, cleans and cuts takes into segments, with their mirror images, features and\n"
    "                 manifest entries, and lists new segments in <dir>/captions.json to caption\n"
    "motion captions  puts the captions from <dir>/captions.json into <dir>/manifest.json\n"
    "motion check     checks licences, captions and sets, and that pinned feet hold on short and tall bodies\n";

using Common::ToolErrorCode;
using Common::ToolResult;

ToolResult<Command> usageError(std::string message) {
    return Common::toolFailure<Command>(ToolErrorCode::INVALID_ARGUMENT, std::move(message));
}

/// An option, the field it fills and the commands that take it.
struct OptionRule {
    std::string_view m_name;
    std::optional<std::filesystem::path> Command::*m_field;
    std::initializer_list<CommandKind> m_kinds;
};

const std::array<OptionRule, 6> OPTIONS = {{
    {"--anny", &Command::m_anny, {CommandKind::BUILD, CommandKind::MOTION_PREPARE, CommandKind::MOTION_CHECK}},
    {"--wardrobe", &Command::m_wardrobe, {CommandKind::BUILD}},
    {"--output", &Command::m_output, {CommandKind::BUILD}},
    {"--source", &Command::m_source, {CommandKind::MOTION_PREPARE}},
    {"--asf", &Command::m_asf, {CommandKind::MOTION_PREPARE}},
    {"--dataset",
     &Command::m_dataset,
     {CommandKind::MOTION_PREPARE, CommandKind::MOTION_CAPTIONS, CommandKind::MOTION_CHECK}},
}};

std::string_view commandName(CommandKind kind) {
    switch (kind) {
        case CommandKind::BUILD:
            return "md build";
        case CommandKind::VALIDATE:
            return "md validate";
        case CommandKind::MOTION_BONES:
            return "md motion bones";
        case CommandKind::MOTION_PREPARE:
            return "md motion prepare";
        case CommandKind::MOTION_CAPTIONS:
            return "md motion captions";
        case CommandKind::MOTION_CHECK:
            return "md motion check";
        case CommandKind::HELP:
        case CommandKind::VERSION:
            break;
    }
    return "md";
}

std::optional<CommandKind> motionKind(std::string_view action) {
    if (action == "bones") {
        return CommandKind::MOTION_BONES;
    }
    if (action == "prepare") {
        return CommandKind::MOTION_PREPARE;
    }
    if (action == "captions") {
        return CommandKind::MOTION_CAPTIONS;
    }
    if (action == "check") {
        return CommandKind::MOTION_CHECK;
    }
    return std::nullopt;
}

/// What a command needs once its options are read; empty when it has it.
std::optional<std::string> missing(const Command& command) {
    switch (command.m_kind) {
        case CommandKind::BUILD:
            if (!command.m_anny || !command.m_output) {
                return "md build needs --anny and --output";
            }
            return command.m_specs.empty() ? std::optional<std::string>("no spec given") : std::nullopt;
        case CommandKind::VALIDATE:
            return command.m_specs.empty() ? std::optional<std::string>("no spec given") : std::nullopt;
        case CommandKind::MOTION_BONES:
            return command.m_specs.size() != 1 ? std::optional<std::string>("md motion bones takes one file")
                                               : std::nullopt;
        case CommandKind::MOTION_PREPARE:
            if (!command.m_anny || !command.m_source || !command.m_dataset) {
                return "md motion prepare needs --anny, --source and --dataset";
            }
            return command.m_specs.empty() ? std::optional<std::string>("no take given") : std::nullopt;
        case CommandKind::MOTION_CAPTIONS:
        case CommandKind::MOTION_CHECK:
            if (!command.m_specs.empty()) {
                return std::string(commandName(command.m_kind)) + " takes no files";
            }
            if (!command.m_dataset || (command.m_kind == CommandKind::MOTION_CHECK && !command.m_anny)) {
                return command.m_kind == CommandKind::MOTION_CHECK ? "md motion check needs --anny and --dataset"
                                                                   : "md motion captions needs --dataset";
            }
            return std::nullopt;
        case CommandKind::HELP:
        case CommandKind::VERSION:
            break;
    }
    return std::nullopt;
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
    std::size_t first = 1;
    if (arguments[0] == "build") {
        command.m_kind = CommandKind::BUILD;
    } else if (arguments[0] == "validate") {
        command.m_kind = CommandKind::VALIDATE;
    } else if (arguments[0] == "motion") {
        const std::optional<CommandKind> kind = arguments.size() > 1 ? motionKind(arguments[1]) : std::nullopt;
        if (!kind) {
            return usageError(
                arguments.size() > 1 ? "unknown motion command " + std::string(arguments[1])
                                     : std::string("md motion needs bones, prepare, captions or check"));
        }
        command.m_kind = *kind;
        first = 2;
    } else {
        return usageError("unknown command " + std::string(arguments[0]));
    }
    for (std::size_t i = first; i < arguments.size(); ++i) {
        const std::string_view argument = arguments[i];
        if (!argument.starts_with("--")) {
            command.m_specs.emplace_back(argument);
            continue;
        }
        const auto rule = std::ranges::find(OPTIONS, argument, &OptionRule::m_name);
        if (rule == OPTIONS.end()) {
            return usageError("unknown option " + std::string(argument));
        }
        if (std::ranges::find(rule->m_kinds, command.m_kind) == rule->m_kinds.end()) {
            return usageError(
                std::string(argument) + " is not an option of " + std::string(commandName(command.m_kind)));
        }
        if (i + 1 >= arguments.size()) {
            return usageError(std::string(argument) + " needs a value");
        }
        command.*(rule->m_field) = std::filesystem::path(arguments[++i]);
    }
    if (std::optional<std::string> problem = missing(command)) {
        return usageError(std::move(*problem));
    }
    return ToolResult<Command>::success(std::move(command));
}

}  // namespace MakersDozen::Tools::Cli
