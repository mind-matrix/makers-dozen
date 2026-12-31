#include "MakersDozen/Tools/Cli/CommandLine.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <initializer_list>
#include <locale>
#include <sstream>
#include <system_error>
#include <utility>
#include <variant>

namespace MakersDozen::Tools::Cli {

namespace {

constexpr std::string_view USAGE =
    "usage: md build --anny <model.mdanny> --output <dir> [--wardrobe <dir>] [--release] <spec.character.json>...\n"
    "       md validate <spec.character.json | request.motion.json>...\n"
    "       md motion bones <take.bvh | take.fbx | subject.asf>\n"
    "       md motion prepare --anny <model.mdanny> --source <id.source.json> --dataset <dir> [--asf <subject.asf>]\n"
    "                         [--longest <seconds>] <take.bvh | take.amc | take.fbx>...\n"
    "       md motion captions --dataset <dir>\n"
    "       md motion digest --dataset <dir>\n"
    "       md motion check --anny <model.mdanny> --dataset <dir>\n"
    "       md motion check-physics --anny <model.mdanny> --spec <spec.character.json> [--report <file.json>]\n"
    "                               <clip.json>...\n"
    "       md motion generate --anny <model.mdanny> [--model <motion.gguf> --text-model <text.gguf>] [--threads <n>]\n"
    "                          <request.motion.json>... | --prompt <words> --output <clip.json> [--seconds <s>]\n"
    "                          [--seed <n>] [--takes <n>] [--loop]\n"
    "       md motion fetch-model <name>\n"
    "       md --help | --version\n"
    "\n"
    "build            builds each character spec into <dir>/<name>.glb and <dir>/<name>.report.json; with --release\n"
    "                 it refuses clips that may not be released\n"
    "validate         checks each character spec and each request for a clip, reports every problem, and says when a\n"
    "                 request has changed since its clip was made\n"
    "motion bones     lists a take's joints, to write a source's bone map from\n"
    "motion prepare   retargets, cleans and cuts takes into segments of at most --longest seconds, 10 when it is not\n"
    "                 given, with their mirror images, features and manifest entries, lists new segments in\n"
    "                 <dir>/captions.json to caption, and prints the hours kept and lost by source, reason and action\n"
    "motion captions  puts the captions from <dir>/captions.json into <dir>/manifest.json\n"
    "motion digest    writes each segment's speed, turns, gait, hands and posture into <dir>/digest.json, with what\n"
    "                 its captions say against them\n"
    "motion check     checks licences, captions and sets, captions against what the body does, and that pinned\n"
    "                 feet hold on short and tall bodies\n"
    "motion check-physics  plays each clip through the character's ragdoll on a flat floor and flags the joints that\n"
    "                 cannot follow, flights no jump could last, and feet and balance that cannot be\n"
    "motion generate  makes the clips each request asks for into <name>.clip.json beside it, further takes into\n"
    "                 <name>.2.clip.json and on, with what was understood and measured in <name>.report.json\n"
    "motion fetch-model  downloads a published motion model and checks it\n";

/// The least that `--longest` takes, in seconds: twice the shortest segment.
constexpr double LEAST_LONGEST = 4.0;

using Common::ToolErrorCode;
using Common::ToolResult;

ToolResult<Command> usageError(std::string message) {
    return Common::toolFailure<Command>(ToolErrorCode::INVALID_ARGUMENT, std::move(message));
}

/// An option, the field it fills (a flag for a `bool`, otherwise with the value that follows) and the commands that
/// take it.
struct OptionRule {
    std::string_view m_name;
    std::variant<
        std::optional<std::filesystem::path> Command::*,
        std::optional<std::string> Command::*,
        std::optional<double> Command::*,
        std::optional<std::uint64_t> Command::*,
        bool Command::*>
        m_field;
    std::initializer_list<CommandKind> m_kinds;
};

const std::array<OptionRule, 18> OPTIONS = {{
    {"--anny",
     &Command::m_anny,
     {CommandKind::BUILD,
      CommandKind::MOTION_PREPARE,
      CommandKind::MOTION_CHECK,
      CommandKind::MOTION_CHECK_PHYSICS,
      CommandKind::MOTION_GENERATE}},
    {"--spec", &Command::m_character, {CommandKind::MOTION_CHECK_PHYSICS}},
    {"--report", &Command::m_report, {CommandKind::MOTION_CHECK_PHYSICS}},
    {"--wardrobe", &Command::m_wardrobe, {CommandKind::BUILD}},
    {"--output", &Command::m_output, {CommandKind::BUILD, CommandKind::MOTION_GENERATE}},
    {"--release", &Command::m_release, {CommandKind::BUILD}},
    {"--source", &Command::m_source, {CommandKind::MOTION_PREPARE}},
    {"--asf", &Command::m_asf, {CommandKind::MOTION_PREPARE}},
    {"--longest", &Command::m_longest, {CommandKind::MOTION_PREPARE}},
    {"--dataset",
     &Command::m_dataset,
     {CommandKind::MOTION_PREPARE,
      CommandKind::MOTION_CAPTIONS,
      CommandKind::MOTION_DIGEST,
      CommandKind::MOTION_CHECK}},
    {"--prompt", &Command::m_prompt, {CommandKind::MOTION_GENERATE}},
    {"--seconds", &Command::m_seconds, {CommandKind::MOTION_GENERATE}},
    {"--seed", &Command::m_seed, {CommandKind::MOTION_GENERATE}},
    {"--takes", &Command::m_takes, {CommandKind::MOTION_GENERATE}},
    {"--loop", &Command::m_loop, {CommandKind::MOTION_GENERATE}},
    {"--model", &Command::m_model, {CommandKind::MOTION_GENERATE}},
    {"--text-model", &Command::m_textModel, {CommandKind::MOTION_GENERATE}},
    {"--threads", &Command::m_threads, {CommandKind::MOTION_GENERATE}},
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
        case CommandKind::MOTION_DIGEST:
            return "md motion digest";
        case CommandKind::MOTION_CHECK:
            return "md motion check";
        case CommandKind::MOTION_CHECK_PHYSICS:
            return "md motion check-physics";
        case CommandKind::MOTION_GENERATE:
            return "md motion generate";
        case CommandKind::MOTION_FETCH_MODEL:
            return "md motion fetch-model";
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
    if (action == "digest") {
        return CommandKind::MOTION_DIGEST;
    }
    if (action == "check") {
        return CommandKind::MOTION_CHECK;
    }
    if (action == "check-physics") {
        return CommandKind::MOTION_CHECK_PHYSICS;
    }
    if (action == "generate") {
        return CommandKind::MOTION_GENERATE;
    }
    if (action == "fetch-model") {
        return CommandKind::MOTION_FETCH_MODEL;
    }
    return std::nullopt;
}

/// What `md motion generate` lacks or has too much of.
std::optional<std::string> generateProblem(const Command& command) {
    if (!command.m_anny) {
        return "md motion generate needs --anny";
    }
    if (command.m_model.has_value() != command.m_textModel.has_value()) {
        return "--model and --text-model go together";
    }
    if (command.m_prompt) {
        if (!command.m_specs.empty()) {
            return "md motion generate takes request files or --prompt, not both";
        }
        return command.m_output ? std::nullopt : std::optional<std::string>("--prompt needs --output");
    }
    if (command.m_output || command.m_seconds || command.m_seed || command.m_takes || command.m_loop) {
        return "--output, --seconds, --seed, --takes and --loop go with --prompt; a request file says these itself";
    }
    return command.m_specs.empty() ? std::optional<std::string>("no request given") : std::nullopt;
}

std::optional<double> readNumber(const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double number = 0.0;
    stream >> number;
    return stream && stream.peek() == std::istringstream::traits_type::eof() ? std::optional(number) : std::nullopt;
}

std::optional<std::uint64_t> readCount(std::string_view text) {
    std::uint64_t count = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), count);
    return error == std::errc() && end == text.data() + text.size() ? std::optional(count) : std::nullopt;
}

/// Puts `text` into the field `field` fills; `false` when it is not what the field holds.
bool fill(Command& command, const decltype(OptionRule::m_field)& field, std::string_view text) {
    if (const auto* path = std::get_if<std::optional<std::filesystem::path> Command::*>(&field)) {
        command.*(*path) = std::filesystem::path(text);
        return true;
    }
    if (const auto* words = std::get_if<std::optional<std::string> Command::*>(&field)) {
        command.*(*words) = std::string(text);
        return true;
    }
    if (const auto* number = std::get_if<std::optional<double> Command::*>(&field)) {
        command.*(*number) = readNumber(std::string(text));
        return (command.*(*number)).has_value();
    }
    const auto count = std::get<std::optional<std::uint64_t> Command::*>(field);
    command.*count = readCount(text);
    return (command.*count).has_value();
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
            if (command.m_longest && *command.m_longest < LEAST_LONGEST) {
                return "--longest takes at least 4 seconds";
            }
            return command.m_specs.empty() ? std::optional<std::string>("no take given") : std::nullopt;
        case CommandKind::MOTION_CHECK_PHYSICS:
            if (!command.m_anny || !command.m_character) {
                return "md motion check-physics needs --anny and --spec";
            }
            return command.m_specs.empty() ? std::optional<std::string>("no clip given") : std::nullopt;
        case CommandKind::MOTION_GENERATE:
            return generateProblem(command);
        case CommandKind::MOTION_FETCH_MODEL:
            return command.m_specs.size() != 1
                       ? std::optional<std::string>("md motion fetch-model takes the name of one model")
                       : std::nullopt;
        case CommandKind::MOTION_CAPTIONS:
        case CommandKind::MOTION_DIGEST:
        case CommandKind::MOTION_CHECK:
            if (!command.m_specs.empty()) {
                return std::string(commandName(command.m_kind)) + " takes no files";
            }
            if (!command.m_dataset || (command.m_kind == CommandKind::MOTION_CHECK && !command.m_anny)) {
                return std::string(commandName(command.m_kind)) + (command.m_kind == CommandKind::MOTION_CHECK
                                                                       ? " needs --anny and --dataset"
                                                                       : " needs --dataset");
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
                                     : std::string("md motion needs bones, prepare, captions, digest, check, "
                                                   "check-physics, generate or fetch-model"));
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
        if (const auto* flag = std::get_if<bool Command::*>(&rule->m_field)) {
            command.** flag = true;
            continue;
        }
        if (i + 1 >= arguments.size()) {
            return usageError(std::string(argument) + " needs a value");
        }
        if (!fill(command, rule->m_field, arguments[++i])) {
            return usageError(std::string(argument) + " needs a number, not " + std::string(arguments[i]));
        }
    }
    if (std::optional<std::string> problem = missing(command)) {
        return usageError(std::move(*problem));
    }
    return ToolResult<Command>::success(std::move(command));
}

}  // namespace MakersDozen::Tools::Cli
