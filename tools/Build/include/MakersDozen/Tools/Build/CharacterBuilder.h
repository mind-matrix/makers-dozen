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
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"
#include "MakersDozen/Tools/Surface/Image.h"
#include "MakersDozen/Tools/Surface/Wardrobe.h"

namespace MakersDozen::Tools::Build {

/// The name of the skin region image the export writes next to the Anny model.
inline constexpr std::string_view SKIN_REGIONS_FILE = "skin_regions.png";

/// The name of the face relief image kept next to the Anny model: the height of a scanned face's wrinkles and folds in
/// Anny's texture layout, as `Surface::SkinRelief::m_face` reads it.
inline constexpr std::string_view FACE_RELIEF_FILE = "face_relief.png";

/// The name of the pore tile kept next to the Anny model, as `Surface::SkinRelief::m_pores` reads it.
inline constexpr std::string_view SKIN_PORES_FILE = "skin_pores.png";

/// What a build reads besides the spec.
struct BuildResources {
    /// The Anny body model.
    const Character::AnnyModel* m_model = nullptr;
    /// The skin region image in Anny's texture layout (`SKIN_REGIONS_FILE`).
    const Surface::RgbaImage* m_skinRegions = nullptr;
    /// The face relief image (`FACE_RELIEF_FILE`); may be null to leave the face to the procedural detail.
    const Surface::GreyImage* m_faceRelief = nullptr;
    /// The pore tile (`SKIN_PORES_FILE`); may be null to keep the procedural pores.
    const Surface::GreyImage* m_skinPores = nullptr;
    /// The wardrobe the spec's clothing ids name; may be null when the spec wears nothing.
    const Surface::Wardrobe* m_wardrobe = nullptr;
};

/// A character's bones and the ragdoll that moves them.
struct FittedBody {
    Character::Skeleton m_skeleton;
    Physics::Ragdoll m_ragdoll;
};

/// The skeleton and ragdoll `buildCharacters` gives the body of `spec`. Fails with the failing step's error.
[[nodiscard]] Common::ToolResult<FittedBody> fitBody(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model);

/// The clip in the file `path`: a `.clip.json` file, or a keyed clip (`Motion::KEYED_CLIP_EXTENSION`), which is sampled
/// on the canonical skeleton of `model`. Fails with the error of reading or parsing it.
[[nodiscard]] Common::ToolResult<Motion::MotionClip> loadClip(
    const std::filesystem::path& path,
    const Character::AnnyModel& model);

/// What a build is for.
struct BuildOptions {
    /// Whether the characters are to be released, which refuses every clip whose terms do not allow it.
    bool m_release = false;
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
    /// The clip's `Motion::ClipProvenance::m_terms`.
    std::string m_terms{};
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
    /// The mesh's morph targets: two per creator shape parameter, one fewer where the spec's value is at an end.
    std::uint32_t m_morphTargets = 0;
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

/// Builds every character `spec` describes: one per skin tint, outfit and hair style its creator offers, each tint
/// with each outfit and each hair style (worn after the outfit) and named `<name>-<tint>-<outfit>-<hair style>` (a
/// part left out when its list is empty), skin tints outermost, or the one character named
/// `<name>` when the spec has no creator choices. Each build evaluates the rest body, stands it in glTF's frame,
/// reduces its rig, builds its skinned mesh, fits its ragdoll and writes it as components on the anchor bones, dresses
/// it from the wardrobe, simplifies body and clothing together to the triangle budget, packs one texture atlas and
/// bakes the skin and garments into it, and fits each of the spec's motion clips to its skeleton with the feet pinned,
/// as an animation, a keyed clip first sampled on the canonical skeleton (`Motion::sampleKeyedClip`). For each creator
/// shape parameter it adds a morph target that takes the dressed mesh to the parameter at 1 and one that takes it to 0,
/// measured with the bones moved, and writes the bone moves as `md.BoneShape` components and the sliders as an
/// `md.CharacterShape` component on the root node; a spec with a creator also gets an `md.CreatorKit` component there
/// listing the choices and every variant. Decal images and clips are found relative to `specDirectory`. Fails with
/// `INVALID_ARGUMENT` when a resource is missing, a clothing id is not in the wardrobe, an outfit colours a textured
/// garment, a shape parameter is one the model holds fixed, two clips share a name or a clip may not be released in a
/// build that is, and with the failing step's error otherwise.
[[nodiscard]] Common::ToolResult<std::vector<BuiltCharacter>> buildCharacters(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory,
    const BuildOptions& options = {});

/// Builds the one character `spec` describes, as `buildCharacters` does. Fails with `INVALID_ARGUMENT` when its
/// creator offers more than one combination of skin tint, outfit and hair style.
[[nodiscard]] Common::ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory,
    const BuildOptions& options = {});

/// The JSON of `report`.
[[nodiscard]] nlohmann::json reportJson(const BuildReport& report);

/// Writes `character` into `outputDirectory` as `<name>.glb` and `<name>.report.json`.
[[nodiscard]] Common::ToolResult<void> writeCharacter(
    const BuiltCharacter& character,
    const std::filesystem::path& outputDirectory);

}  // namespace MakersDozen::Tools::Build
