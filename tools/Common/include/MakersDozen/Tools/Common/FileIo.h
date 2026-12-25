#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Common {

/// The bytes of the file at `path`. Fails with `IO_FAILED` when it cannot be read.
[[nodiscard]] ToolResult<std::vector<std::byte>> readFileBytes(const std::filesystem::path& path);

/// The text of the file at `path`. Fails with `IO_FAILED` when it cannot be read.
[[nodiscard]] ToolResult<std::string> readFileText(const std::filesystem::path& path);

/// Writes `bytes` to the file at `path`, creating its parent directories and replacing any file there. The file is there
/// only once it is whole: it is written beside its place, as `<path>.<number>.part`, and moved there at the end. Fails
/// with `IO_FAILED` when it cannot be written.
[[nodiscard]] ToolResult<void> writeFileBytes(const std::filesystem::path& path, std::span<const std::byte> bytes);

/// Writes `text` to the file at `path` as `writeFileBytes` does.
[[nodiscard]] ToolResult<void> writeFileText(const std::filesystem::path& path, std::string_view text);

}  // namespace MakersDozen::Tools::Common
