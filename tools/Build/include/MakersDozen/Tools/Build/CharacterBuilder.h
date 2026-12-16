#pragma once

#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterSpec.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"

namespace MakersDozen::Tools::Build {

/// What a build produced, for the report written next to the glTF.
struct BuildReport {
    std::string m_name;
    std::uint32_t m_vertices = 0;
    std::uint32_t m_triangles = 0;
    std::uint32_t m_bones = 0;
    std::uint32_t m_skinJoints = 0;
    /// Things the build did differently from what the spec asked, each a sentence.
    std::vector<std::string> m_warnings;
};

/// A character built from its spec, ready to write.
struct BuiltCharacter {
    Gltf::CharacterAsset m_asset;
    BuildReport m_report;
};

/// Builds the character `spec` describes from `model`: evaluates its rest body, stands it in glTF's frame, reduces
/// its rig and builds its skinned mesh. Files the spec names are found relative to `specDirectory`.
[[nodiscard]] Common::ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory);

/// The JSON of `report`.
[[nodiscard]] nlohmann::json reportJson(const BuildReport& report);

/// Writes `character` into `outputDirectory` as `<name>.glb` and `<name>.report.json`.
[[nodiscard]] Common::ToolResult<void> writeCharacter(
    const BuiltCharacter& character,
    const std::filesystem::path& outputDirectory);

}  // namespace MakersDozen::Tools::Build
