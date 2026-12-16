#pragma once

#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterSpec.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "MakersDozen/Tools/Surface/Image.h"
#include "MakersDozen/Tools/Surface/Wardrobe.h"

namespace MakersDozen::Tools::Build {

/// The name of the skin region image the export writes next to the Anny model.
inline constexpr std::string_view SKIN_REGIONS_FILE = "skin_regions.png";

/// What a build reads besides the spec.
struct BuildResources {
    /// The Anny body model.
    const Character::AnnyModel* m_model = nullptr;
    /// The skin region image in Anny's texture layout (`SKIN_REGIONS_FILE`).
    const Surface::RgbaImage* m_skinRegions = nullptr;
    /// The wardrobe the spec's clothing ids name; may be null when the spec wears nothing.
    const Surface::Wardrobe* m_wardrobe = nullptr;
};

/// A garment the character wears, with the terms it comes under.
struct GarmentRecord {
    std::string m_id;
    std::string m_name;
    std::string m_author;
    std::string m_licence;
};

/// A motion clip the character plays, with where it came from and how well its feet hold.
struct ClipRecord {
    std::string m_name;
    std::string m_source;
    std::string m_take;
    std::string m_licence;
    std::string m_attribution;
    std::uint32_t m_frames = 0;
    double m_seconds = 0.0;
    /// The largest distance a pinned foot moves during one contact, in metres.
    double m_footDrift = 0.0;
};

/// What a build produced, for the report written next to the glTF.
struct BuildReport {
    std::string m_name;
    std::uint32_t m_vertices = 0;
    std::uint32_t m_triangles = 0;
    /// The spec's triangle budget for the most detailed mesh.
    std::uint32_t m_triangleBudget = 0;
    std::uint32_t m_bones = 0;
    std::uint32_t m_skinJoints = 0;
    /// The atlas's side in texels.
    std::uint32_t m_textureSize = 0;
    /// The ragdoll's bodies and their total mass in kilograms.
    std::uint32_t m_ragdollBodies = 0;
    double m_mass = 0.0;
    std::vector<GarmentRecord> m_garments;
    std::vector<ClipRecord> m_clips;
    /// Things the build did differently from what the spec asked, each a sentence.
    std::vector<std::string> m_warnings;
};

/// A character built from its spec, ready to write.
struct BuiltCharacter {
    Gltf::CharacterAsset m_asset;
    BuildReport m_report;
};

/// Builds the character `spec` describes: evaluates its rest body, stands it in glTF's frame, reduces its rig,
/// builds its skinned mesh, fits its ragdoll and writes it as components on the anchor bones, dresses it from the
/// wardrobe, simplifies body and clothing together to the triangle budget,
/// packs one texture atlas and bakes the skin and garments into it, and fits each of the spec's motion clips to its
/// skeleton with the feet pinned, as an animation. Decal images and clips are found relative to `specDirectory`.
/// Fails with `INVALID_ARGUMENT` when a resource is missing, a clothing id is not in the wardrobe or two clips share
/// a name, and with the failing step's error otherwise.
[[nodiscard]] Common::ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory);

/// The JSON of `report`.
[[nodiscard]] nlohmann::json reportJson(const BuildReport& report);

/// Writes `character` into `outputDirectory` as `<name>.glb` and `<name>.report.json`.
[[nodiscard]] Common::ToolResult<void> writeCharacter(
    const BuiltCharacter& character,
    const std::filesystem::path& outputDirectory);

}  // namespace MakersDozen::Tools::Build
