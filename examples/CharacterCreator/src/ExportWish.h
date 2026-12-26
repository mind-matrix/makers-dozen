/// \file
/// What a person asks to be exported.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "CreatorCommand.h"
#include "MakersDozen/Creator/CharacterExport.h"
#include "MakersDozen/Creator/CharacterLevels.h"

namespace MakersDozen::CharacterCreator {

/// A file to write the character into.
struct ExportWish {
    /// What the file is called.
    std::string_view m_file{};
    Creator::ExportFormat m_format = Creator::ExportFormat::GLTF;
    std::vector<Creator::ExportDetail> m_details{};
    std::uint32_t m_texels = 2048;
    std::size_t m_joints = 8;
    /// The clips of a library, or none for all of them.
    std::vector<std::size_t> m_clips{};
};

/// Reads `command`, whose verb is `EXPORT`, for a library of `clips` clips. Returns `std::nullopt` when it names no
/// format, no detail or no clip there is.
[[nodiscard]] std::optional<ExportWish> exportWish(const CreatorCommand& command, std::size_t clips);

}  // namespace MakersDozen::CharacterCreator
