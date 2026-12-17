#include "MakersDozen/Tools/Build/CharacterBuilder.h"

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"
#include "MakersDozen/Tools/Surface/Atlas.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"
#include "MakersDozen/Tools/Surface/GarmentShader.h"
#include "MakersDozen/Tools/Surface/SkinShader.h"
#include "MakersDozen/Tools/Surface/TriangleBudget.h"

namespace MakersDozen::Tools::Build {

namespace {

constexpr std::string_view FORMAT_KEY = "makersDozen";
constexpr std::string_view LOD_LEVELS_KEY = "junk.lod.levels";
constexpr std::string_view LOD_RATIO_KEY = "junk.lod.ratio";
constexpr std::uint32_t REPORT_FORMAT_VERSION = 1;
constexpr std::uint32_t ATLAS_PADDING = 4;
constexpr float SKIN_ATLAS_SCALE = 1.0f;
constexpr float SMALLEST_GARMENT_ATLAS_SCALE = 1.0f / 16.0f;
constexpr std::string_view AGE_PHENOTYPE = "age";
constexpr std::string_view WRINKLE_ONSET_VARIATION = "young";
constexpr std::string_view WRINKLE_FULL_VARIATION = "old";
constexpr std::uint32_t FNV_OFFSET = 2166136261u;
constexpr std::uint32_t FNV_PRIME = 16777619u;
/// The pinned foot drift, in metres, past which a build warns that a clip's feet slide.
constexpr double FOOT_DRIFT_WARNING = 0.01;

using Common::ToolErrorCode;
using Common::ToolResult;

std::uint32_t nameSeed(std::string_view name) {
    std::uint32_t seed = FNV_OFFSET;
    for (const char character : name) {
        seed = (seed ^ static_cast<std::uint8_t>(character)) * FNV_PRIME;
    }
    return seed;
}

double anchorOf(const Character::AnnyModel& model, std::string_view variation) {
    const std::vector<std::string>& names = model.variationGroups().at(std::string(AGE_PHENOTYPE));
    const std::vector<double>& anchors = model.anchors().at(std::string(AGE_PHENOTYPE));
    const auto found = std::ranges::find(names, variation);
    return anchors[static_cast<std::size_t>(found - names.begin())];
}

double wrinklesForAge(const Character::AnnyModel& model, double age) {
    const double onset = anchorOf(model, WRINKLE_ONSET_VARIATION);
    const double full = anchorOf(model, WRINKLE_FULL_VARIATION);
    return std::clamp((age - onset) / (full - onset), 0.0, 1.0);
}

bool hasAgeAnchors(const Character::AnnyModel& model) {
    const auto names = model.variationGroups().find(AGE_PHENOTYPE);
    const auto anchors = model.anchors().find(AGE_PHENOTYPE);
    return names != model.variationGroups().end() && anchors != model.anchors().end() &&
           names->second.size() == anchors->second.size() &&
           std::ranges::find(names->second, WRINKLE_ONSET_VARIATION) != names->second.end() &&
           std::ranges::find(names->second, WRINKLE_FULL_VARIATION) != names->second.end();
}

ToolResult<std::vector<Surface::SkinDecal>> loadDecals(
    const Character::SkinSpec& skin,
    const std::filesystem::path& specDirectory) {
    std::vector<Surface::SkinDecal> decals;
    for (const Character::DecalSpec& decal : skin.m_decals) {
        ToolResult<Surface::RgbaImage> image = Surface::loadImage(specDirectory / decal.m_image);
        if (!image) {
            return ToolResult<std::vector<Surface::SkinDecal>>::failure(image.error());
        }
        decals.push_back(Surface::SkinDecal{
            .m_image = std::move(image.value()),
            .m_center = decal.m_center,
            .m_size = decal.m_size,
            .m_opacity = decal.m_opacity});
    }
    return ToolResult<std::vector<Surface::SkinDecal>>::success(std::move(decals));
}

ToolResult<std::vector<Motion::MotionClip>> loadClips(
    const Character::CharacterSpec& spec,
    const std::filesystem::path& specDirectory) {
    std::vector<Motion::MotionClip> clips;
    for (const std::string& path : spec.m_clips) {
        ToolResult<std::string> text = Common::readFileText(specDirectory / path);
        if (!text) {
            return ToolResult<std::vector<Motion::MotionClip>>::failure(text.error());
        }
        ToolResult<Motion::MotionClip> clip = Motion::parseClipJson(text.value());
        if (!clip) {
            return Common::toolFailure<std::vector<Motion::MotionClip>>(
                clip.error().m_code, "clip " + path + ": " + clip.error().m_message);
        }
        if (std::ranges::any_of(
                clips, [&](const Motion::MotionClip& other) { return other.m_name == clip.value().m_name; })) {
            return Common::toolFailure<std::vector<Motion::MotionClip>>(
                ToolErrorCode::INVALID_ARGUMENT, "clip " + path + " repeats the name " + clip.value().m_name);
        }
        clips.push_back(std::move(clip.value()));
    }
    return ToolResult<std::vector<Motion::MotionClip>>::success(std::move(clips));
}

nlohmann::json clipJson(const ClipRecord& clip) {
    return nlohmann::json{
        {"name", clip.m_name},
        {"source", clip.m_source},
        {"take", clip.m_take},
        {"licence", clip.m_licence},
        {"attribution", clip.m_attribution},
        {"frames", clip.m_frames},
        {"seconds", clip.m_seconds},
        {"footDrift", clip.m_footDrift}};
}

ToolResult<std::vector<const Surface::Garment*>> outfit(
    const Character::CharacterSpec& spec,
    const Surface::Wardrobe* wardrobe) {
    std::vector<const Surface::Garment*> garments;
    for (const std::string& id : spec.m_clothing) {
        const Surface::Garment* garment = wardrobe == nullptr ? nullptr : wardrobe->find(id);
        if (garment == nullptr) {
            return Common::toolFailure<std::vector<const Surface::Garment*>>(
                ToolErrorCode::INVALID_ARGUMENT,
                wardrobe == nullptr ? "clothing " + id + " needs a wardrobe"
                                    : "clothing " + id + " is not in the wardrobe");
        }
        garments.push_back(garment);
    }
    return ToolResult<std::vector<const Surface::Garment*>>::success(std::move(garments));
}

float garmentAtlasScale(const Surface::Garment& garment, std::uint32_t textureSize) {
    if (!garment.m_texture) {
        return SMALLEST_GARMENT_ATLAS_SCALE;
    }
    const float scale = static_cast<float>(garment.m_texture->m_width) / static_cast<float>(textureSize);
    return std::clamp(scale, SMALLEST_GARMENT_ATLAS_SCALE, SKIN_ATLAS_SCALE);
}

ToolResult<Gltf::PngImage> png(std::string name, const Surface::RgbaImage& image) {
    ToolResult<std::vector<std::byte>> bytes = Surface::encodePng(image);
    if (!bytes) {
        return ToolResult<Gltf::PngImage>::failure(bytes.error());
    }
    return ToolResult<Gltf::PngImage>::success(
        Gltf::PngImage{.m_name = std::move(name), .m_bytes = std::move(bytes.value())});
}

nlohmann::json garmentJson(const GarmentRecord& garment) {
    return nlohmann::json{
        {"id", garment.m_id}, {"name", garment.m_name}, {"author", garment.m_author}, {"licence", garment.m_licence}};
}

}  // namespace

ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory) {
    if (resources.m_model == nullptr || resources.m_skinRegions == nullptr) {
        return Common::toolFailure<BuiltCharacter>(
            ToolErrorCode::INVALID_ARGUMENT, "a build needs the Anny model and its skin region image");
    }
    const Character::AnnyModel& model = *resources.m_model;
    if (!spec.m_skin.m_wrinkles && !hasAgeAnchors(model)) {
        return Common::toolFailure<BuiltCharacter>(
            ToolErrorCode::INVALID_DATA, "the Anny model has no young and old age anchors to derive wrinkles from");
    }
    ToolResult<std::vector<const Surface::Garment*>> garments = outfit(spec, resources.m_wardrobe);
    if (!garments) {
        return ToolResult<BuiltCharacter>::failure(garments.error());
    }
    ToolResult<std::vector<Surface::SkinDecal>> decals = loadDecals(spec.m_skin, specDirectory);
    if (!decals) {
        return ToolResult<BuiltCharacter>::failure(decals.error());
    }
    ToolResult<std::vector<Motion::MotionClip>> clips = loadClips(spec, specDirectory);
    if (!clips) {
        return ToolResult<BuiltCharacter>::failure(clips.error());
    }

    BuiltCharacter built;
    BuildReport& report = built.m_report;
    report.m_name = spec.m_name;
    for (const std::string& ignored : Character::ignoredPhenotypes(model, spec.m_phenotype)) {
        report.m_warnings.push_back(
            "body.phenotype." + ignored + " was held at 0.5 because this Anny model does not let it be set");
    }

    const Character::RestBody body = Character::toGltfFrame(Character::evaluateRestBody(model, spec.m_phenotype));
    ToolResult<Character::RigReduction> reduction =
        Character::reduceRig(model.boneLabels(), model.boneParents(), spec.m_rig);
    if (!reduction) {
        return ToolResult<BuiltCharacter>::failure(reduction.error());
    }
    const Character::CharacterMesh bodyMesh = Character::buildBodyMesh(model, body, reduction.value());
    Character::Skeleton skeleton = Character::buildSkeleton(model, body, reduction.value());
    ToolResult<Physics::Ragdoll> ragdoll =
        Physics::fitRagdoll(skeleton, bodyMesh, spec.m_ragdoll.m_profile, Character::resolvedJointLimits(spec));
    if (!ragdoll) {
        return ToolResult<BuiltCharacter>::failure(ragdoll.error());
    }
    ToolResult<Surface::SurfacedMesh> dressed = Surface::dressBody(model, body, bodyMesh, garments.value());
    if (!dressed) {
        return ToolResult<BuiltCharacter>::failure(dressed.error());
    }
    const Surface::BudgetedMesh budgeted = Surface::fitTriangleBudget(dressed.value(), spec.m_lod.m_lod0Triangles);
    if (!budgeted.m_withinBudget) {
        report.m_warnings.push_back(
            "lod.lod0Triangles could not be met without tearing seams; the mesh keeps " +
            std::to_string(budgeted.m_mesh.m_mesh.m_indices.size() / 3) + " triangles");
    }

    std::vector<float> atlasScales{SKIN_ATLAS_SCALE};
    for (const Surface::Garment* garment : garments.value()) {
        atlasScales.push_back(garmentAtlasScale(*garment, spec.m_textureSize));
    }
    ToolResult<Surface::AtlasedMesh> atlas =
        Surface::packAtlas(budgeted.m_mesh, atlasScales, spec.m_textureSize, ATLAS_PADDING);
    if (!atlas) {
        return ToolResult<BuiltCharacter>::failure(atlas.error());
    }
    const Surface::SkinLayers layers{
        .m_melanin = spec.m_skin.m_melanin,
        .m_hemoglobin = spec.m_skin.m_hemoglobin,
        .m_pores = spec.m_skin.m_pores,
        .m_wrinkles = spec.m_skin.m_wrinkles.value_or(wrinklesForAge(model, spec.m_phenotype.m_age))};
    ToolResult<std::unique_ptr<Surface::SkinShader>> skin =
        Surface::SkinShader::create(layers, *resources.m_skinRegions, std::move(decals.value()), nameSeed(spec.m_name));
    if (!skin) {
        return ToolResult<BuiltCharacter>::failure(skin.error());
    }
    std::vector<std::unique_ptr<Surface::GarmentShader>> garmentShaders;
    std::vector<const Surface::SurfaceShader*> shaders{skin.value().get()};
    for (const Surface::Garment* garment : garments.value()) {
        garmentShaders.push_back(std::make_unique<Surface::GarmentShader>(*garment));
        shaders.push_back(garmentShaders.back().get());
        report.m_garments.push_back(GarmentRecord{
            .m_id = garment->m_id,
            .m_name = garment->m_name,
            .m_author = garment->m_author,
            .m_licence = garment->m_licence});
    }
    const Surface::AtlasMaps maps = Surface::bakeAtlas(atlas.value(), shaders, ATLAS_PADDING);

    for (const Motion::MotionClip& clip : clips.value()) {
        ToolResult<Motion::FittedClip> fitted = Motion::fitClip(clip, skeleton);
        if (!fitted) {
            return Common::toolFailure<BuiltCharacter>(
                fitted.error().m_code, "clip " + clip.m_name + ": " + fitted.error().m_message);
        }
        const Motion::FootSlide slide = Motion::measureFootSlide(fitted.value(), skeleton);
        const std::size_t frames = Motion::frameCount(fitted.value());
        report.m_clips.push_back(ClipRecord{
            .m_name = clip.m_name,
            .m_source = clip.m_provenance.m_source,
            .m_take = clip.m_provenance.m_take,
            .m_licence = clip.m_provenance.m_licence,
            .m_attribution = clip.m_provenance.m_attribution,
            .m_frames = static_cast<std::uint32_t>(frames),
            .m_seconds = frames < 2 ? 0.0 : static_cast<double>(frames - 1) * clip.m_frameSeconds,
            .m_footDrift = slide.m_maximumDrift});
        if (slide.m_maximumDrift > FOOT_DRIFT_WARNING) {
            report.m_warnings.push_back(
                "clip " + clip.m_name + " lets a pinned foot drift " +
                std::to_string(static_cast<int>(slide.m_maximumDrift * 1000.0)) +
                " mm, because the leg cannot reach where the foot landed");
        }
        built.m_asset.m_animations.push_back(Motion::toCharacterAnimation(fitted.value()));
    }

    Gltf::CharacterAsset& asset = built.m_asset;
    asset.m_name = spec.m_name;
    asset.m_skeleton = std::move(skeleton);
    for (const Physics::RagdollBody& ragdollBody : ragdoll.value().m_bodies) {
        asset.m_boneExtras[ragdollBody.m_bone][Physics::COMPONENTS_EXTRA] =
            Physics::ragdollComponents(ragdoll.value(), ragdollBody);
    }
    asset.m_mesh = std::move(atlas.value().m_mesh);
    ToolResult<Gltf::PngImage> baseColour = png(spec.m_name + "_baseColor", maps.m_baseColour);
    ToolResult<Gltf::PngImage> normal = png(spec.m_name + "_normal", maps.m_normal);
    if (!baseColour || !normal) {
        return ToolResult<BuiltCharacter>::failure(!baseColour ? baseColour.error() : normal.error());
    }
    asset.m_images.push_back(std::move(baseColour.value()));
    asset.m_images.push_back(std::move(normal.value()));
    asset.m_material.m_name = spec.m_name + "_material";
    asset.m_material.m_roughnessFactor = static_cast<float>(spec.m_skin.m_roughness);
    asset.m_material.m_baseColorImage = 0;
    asset.m_material.m_normalImage = 1;

    nlohmann::json garmentList = nlohmann::json::array();
    for (const GarmentRecord& garment : report.m_garments) {
        garmentList.push_back(garmentJson(garment));
    }
    nlohmann::json clipList = nlohmann::json::array();
    for (const ClipRecord& clip : report.m_clips) {
        clipList.push_back(clipJson(clip));
    }
    asset.m_meshExtras = nlohmann::json{
        {std::string(LOD_LEVELS_KEY), spec.m_lod.m_levels}, {std::string(LOD_RATIO_KEY), spec.m_lod.m_ratio}};
    asset.m_assetExtras[FORMAT_KEY] = nlohmann::json{
        {"formatVersion", REPORT_FORMAT_VERSION},
        {"rig", Character::rigProfileName(spec.m_rig)},
        {"role", Character::characterRoleName(spec.m_role)},
        {"ragdoll", Character::ragdollProfileName(spec.m_ragdoll.m_profile)},
        {"jointLimits", Character::jointLimitStyleName(Character::resolvedJointLimits(spec))},
        {"garments", garmentList},
        {"clips", clipList}};

    report.m_vertices = static_cast<std::uint32_t>(asset.m_mesh.m_vertices.size());
    report.m_triangles = static_cast<std::uint32_t>(asset.m_mesh.m_indices.size() / 3);
    report.m_triangleBudget = spec.m_lod.m_lod0Triangles;
    report.m_bones = static_cast<std::uint32_t>(asset.m_skeleton.m_names.size());
    report.m_skinJoints = static_cast<std::uint32_t>(asset.m_skeleton.m_joints.size());
    report.m_textureSize = spec.m_textureSize;
    report.m_ragdollBodies = static_cast<std::uint32_t>(ragdoll.value().m_bodies.size());
    report.m_mass = ragdoll.value().m_mass;
    return ToolResult<BuiltCharacter>::success(std::move(built));
}

nlohmann::json reportJson(const BuildReport& report) {
    nlohmann::json garments = nlohmann::json::array();
    for (const GarmentRecord& garment : report.m_garments) {
        garments.push_back(garmentJson(garment));
    }
    nlohmann::json clips = nlohmann::json::array();
    for (const ClipRecord& clip : report.m_clips) {
        clips.push_back(clipJson(clip));
    }
    return nlohmann::json{
        {"formatVersion", REPORT_FORMAT_VERSION},
        {"name", report.m_name},
        {"vertices", report.m_vertices},
        {"triangles", report.m_triangles},
        {"triangleBudget", report.m_triangleBudget},
        {"bones", report.m_bones},
        {"skinJoints", report.m_skinJoints},
        {"textureSize", report.m_textureSize},
        {"ragdollBodies", report.m_ragdollBodies},
        {"mass", report.m_mass},
        {"garments", garments},
        {"clips", clips},
        {"warnings", report.m_warnings}};
}

ToolResult<void> writeCharacter(const BuiltCharacter& character, const std::filesystem::path& outputDirectory) {
    ToolResult<std::vector<std::byte>> glb = Gltf::writeCharacterGlb(character.m_asset);
    if (!glb) {
        return ToolResult<void>::failure(glb.error());
    }
    const std::string& name = character.m_report.m_name;
    if (ToolResult<void> written = Common::writeFileBytes(outputDirectory / (name + ".glb"), glb.value()); !written) {
        return written;
    }
    return Common::writeFileText(
        outputDirectory / (name + ".report.json"), reportJson(character.m_report).dump(4) + "\n");
}

}  // namespace MakersDozen::Tools::Build
