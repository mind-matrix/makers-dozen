#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Cli {

/// What `md` was asked to do.
enum class CommandKind : std::uint8_t {
    /// Print the usage text.
    HELP,
    /// Print the version.
    VERSION,
    /// Check specs without building them.
    VALIDATE,
    /// Build specs into glTF files.
    BUILD,
    /// List the joints of a motion capture take or skeleton, to write a bone map from.
    MOTION_BONES,
    /// Turn motion capture takes into dataset segments, features and manifest entries.
    MOTION_PREPARE,
    /// Put the captions file's captions into the dataset manifest.
    MOTION_CAPTIONS,
    /// Write the facts of each segment of a dataset, and what its captions say against them, into `digest.json`.
    MOTION_DIGEST,
    /// Check a dataset: licences, captions, sets, and foot slide on short and tall bodies.
    MOTION_CHECK,
    /// Play clips through a character's ragdoll and flag what it cannot follow.
    MOTION_CHECK_PHYSICS,
    /// Make clips from words and other requests with a text-to-motion model.
    MOTION_GENERATE,
    /// Bring a published text-to-motion model onto this machine.
    MOTION_FETCH_MODEL,
};

/// A parsed `md` command line.
struct Command {
    CommandKind m_kind = CommandKind::HELP;
    /// The files the command works on: character specs, motion capture takes, clips or requests for clips.
    std::vector<std::filesystem::path> m_specs;
    std::optional<std::filesystem::path> m_anny;
    std::optional<std::filesystem::path> m_wardrobe;
    std::optional<std::filesystem::path> m_output;
    /// Whether the characters are built to be released.
    bool m_release = false;
    /// The motion source (`.source.json`) the takes come from.
    std::optional<std::filesystem::path> m_source;
    /// The ASF skeleton of ASF/AMC takes, when it is not `<subject>.asf` beside them.
    std::optional<std::filesystem::path> m_asf;
    /// How long the segments that takes are cut into last at most, in seconds.
    std::optional<double> m_longest;
    /// The dataset directory, which holds `manifest.json`, `captions.json`, `digest.json`, `clips/` and `features/`.
    std::optional<std::filesystem::path> m_dataset;
    /// The character spec whose body plays the clips.
    std::optional<std::filesystem::path> m_character;
    /// Where to write the numbers behind what the command prints.
    std::optional<std::filesystem::path> m_report;
    /// The words to make a clip from without a request file, and what else such a request can say.
    std::optional<std::string> m_prompt;
    std::optional<double> m_seconds;
    std::optional<std::uint64_t> m_seed;
    std::optional<std::uint64_t> m_takes;
    bool m_loop = false;
    /// The files of a motion model and of its text model, in place of a published one.
    std::optional<std::filesystem::path> m_model;
    std::optional<std::filesystem::path> m_textModel;
    /// How many threads the model may use; one per free core when absent.
    std::optional<std::uint64_t> m_threads;
};

/// The usage text of `md`.
[[nodiscard]] std::string_view usageText() noexcept;

/// Parses `arguments` (without the program name). Fails with `INVALID_ARGUMENT` naming the argument that is wrong.
[[nodiscard]] Common::ToolResult<Command> parseCommandLine(std::span<const std::string_view> arguments);

}  // namespace MakersDozen::Tools::Cli
