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
};

/// A parsed `md` command line.
struct Command {
    CommandKind m_kind = CommandKind::HELP;
    std::vector<std::filesystem::path> m_specs;
    std::optional<std::filesystem::path> m_anny;
    std::optional<std::filesystem::path> m_wardrobe;
    std::optional<std::filesystem::path> m_output;
};

/// The usage text of `md`.
[[nodiscard]] std::string_view usageText() noexcept;

/// Parses `arguments` (without the program name). Fails with `INVALID_ARGUMENT` naming the argument that is wrong.
[[nodiscard]] Common::ToolResult<Command> parseCommandLine(std::span<const std::string_view> arguments);

}  // namespace MakersDozen::Tools::Cli
