#include "MakersDozen/Tools/Build/CharacterBuilder.h"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipExport.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/KeyedClip.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"
#include "MakersDozen/Tools/Surface/Atlas.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"
#include "MakersDozen/Tools/Surface/GarmentShader.h"
#include "MakersDozen/Tools/Surface/MeshParts.h"
#include "MakersDozen/Tools/Surface/SkinShader.h"
#include "MakersDozen/Tools/Surface/SwayChains.h"
#include "MakersDozen/Tools/Surface/TriangleBudget.h"

namespace MakersDozen::Tools::Build {

namespace {

constexpr std::string_view FORMAT_KEY = "makersDozen";
constexpr std::string_view LOD_LEVELS_KEY = "junk.lod.levels";
constexpr std::string_view LOD_RATIO_KEY = "junk.lod.ratio";
constexpr std::uint32_t REPORT_FORMAT_VERSION = 1;
constexpr std::uint32_t ATLAS_PADDING = 4;
constexpr float BODY_ATLAS_DENSITY = 1.0f;
constexpr float FACE_ATLAS_DENSITY = 2.5f;
constexpr float HAND_ATLAS_DENSITY = 1.5f;
constexpr float UNTEXTURED_ATLAS_DENSITY = 1.0f / 16.0f;
constexpr std::string_view HEAD_BONE = "head";
constexpr std::array<std::string_view, 2> HAND_BONES{"wrist.L", "wrist.R"};
constexpr std::size_t COLOUR_CHANNELS = 3;
constexpr std::string_view AGE_PHENOTYPE = "age";
constexpr std::string_view WRINKLE_ONSET_VARIATION = "young";
constexpr std::string_view WRINKLE_FULL_VARIATION = "old";
constexpr std::uint32_t FNV_OFFSET = 2166136261u;
constexpr std::uint32_t FNV_PRIME = 16777619u;
/// The pinned foot drift, in metres, past which a build warns that a clip's feet slide.
constexpr double FOOT_DRIFT_WARNING = 0.01;
constexpr std::string_view RAISE_SUFFIX = "_raise";
constexpr std::string_view LOWER_SUFFIX = "_lower";
constexpr std::string_view SHAPE_COMPONENT = "md.CharacterShape";
constexpr std::string_view BONE_SHAPE_COMPONENT = "md.BoneShape";
constexpr std::string_view CREATOR_KIT_COMPONENT = "md.CreatorKit";
constexpr double SMALLEST_BONE_OFFSET = 1.0e-6;
constexpr std::string_view SPRING_CHAIN_KEY = "junk.springChain";
constexpr std::string_view SPRING_COLLIDERS_KEY = "junk.springColliders";
constexpr float SWAY_DRAG = 5.0f;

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

ToolResult<Motion::MotionClip> readKeyedClip(
    std::string_view text,
    const Character::AnnyModel& model,
    std::optional<Motion::ClipSkeleton>& canonical) {
    ToolResult<Motion::KeyedClip> keyed = Motion::parseKeyedClipJson(text);
    if (!keyed) {
        return ToolResult<Motion::MotionClip>::failure(keyed.error());
    }
    if (!canonical) {
        ToolResult<Motion::ClipSkeleton> skeleton = Motion::canonicalSkeleton(model);
        if (!skeleton) {
            return ToolResult<Motion::MotionClip>::failure(skeleton.error());
        }
        canonical = std::move(skeleton.value());
    }
    return Motion::sampleKeyedClip(keyed.value(), *canonical);
}

ToolResult<std::vector<Motion::MotionClip>> loadClips(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory) {
    std::vector<Motion::MotionClip> clips;
    std::optional<Motion::ClipSkeleton> canonical;
    for (const std::string& path : spec.m_clips) {
        ToolResult<std::string> text = Common::readFileText(specDirectory / path);
        if (!text) {
            return ToolResult<std::vector<Motion::MotionClip>>::failure(text.error());
        }
        ToolResult<Motion::MotionClip> clip = path.ends_with(Motion::KEYED_CLIP_EXTENSION)
                                                  ? readKeyedClip(text.value(), model, canonical)
                                                  : Motion::parseClipJson(text.value());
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

bool descendsFrom(const Character::Skeleton& skeleton, std::uint32_t bone, std::string_view ancestor) {
    for (auto current = static_cast<std::int32_t>(bone); current >= 0;
         current = skeleton.m_parents[static_cast<std::size_t>(current)]) {
        if (skeleton.m_names[static_cast<std::size_t>(current)] == ancestor) {
            return true;
        }
    }
    return false;
}

float skinAtlasDensity(const Character::Skeleton& skeleton, const Character::MeshVertex& vertex) {
    const std::uint32_t bone = skeleton.m_joints[vertex.m_joints[0]];
    if (descendsFrom(skeleton, bone, HEAD_BONE)) {
        return FACE_ATLAS_DENSITY;
    }
    for (const std::string_view hand : HAND_BONES) {
        if (descendsFrom(skeleton, bone, hand)) {
            return HAND_ATLAS_DENSITY;
        }
    }
    return BODY_ATLAS_DENSITY;
}

std::vector<float> atlasDensities(
    const Surface::SurfacedMesh& mesh,
    const Character::Skeleton& skeleton,
    std::span<const Surface::Garment* const> worn) {
    std::vector<float> densities;
    densities.reserve(mesh.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < mesh.m_mesh.m_vertices.size(); ++vertex) {
        const std::uint32_t surface = mesh.m_vertexSurfaces[vertex];
        if (surface == 0) {
            densities.push_back(skinAtlasDensity(skeleton, mesh.m_mesh.m_vertices[vertex]));
        } else {
            densities.push_back(worn[surface - 1]->m_texture ? BODY_ATLAS_DENSITY : UNTEXTURED_ATLAS_DENSITY);
        }
    }
    return densities;
}

ToolResult<Gltf::PngImage> png(std::string name, const Surface::RgbaImage& image) {
    ToolResult<std::vector<std::byte>> bytes = Surface::encodePng(image);
    if (!bytes) {
        return ToolResult<Gltf::PngImage>::failure(bytes.error());
    }
    return ToolResult<Gltf::PngImage>::success(
        Gltf::PngImage{.m_name = std::move(name), .m_bytes = std::move(bytes.value())});
}

ToolResult<Gltf::CharacterMaterial>
cutoutMaterial(std::string name, const Surface::Garment& garment, std::vector<Gltf::PngImage>& images) {
    Gltf::CharacterMaterial material;
    material.m_name = name + "_material";
    material.m_roughnessFactor = garment.m_roughness;
    material.m_cutout = true;
    if (!garment.m_texture) {
        for (std::size_t channel = 0; channel < COLOUR_CHANNELS; ++channel) {
            material.m_baseColorFactor[channel] = Surface::srgbToLinear(garment.m_colour[channel]);
        }
        return ToolResult<Gltf::CharacterMaterial>::success(std::move(material));
    }
    ToolResult<Gltf::PngImage> image = png(name + "_baseColor", *garment.m_texture);
    if (!image) {
        return ToolResult<Gltf::CharacterMaterial>::failure(image.error());
    }
    material.m_baseColorImage = static_cast<std::uint32_t>(images.size());
    images.push_back(std::move(image.value()));
    return ToolResult<Gltf::CharacterMaterial>::success(std::move(material));
}

nlohmann::json garmentJson(const GarmentRecord& garment) {
    return nlohmann::json{
        {"id", garment.m_id}, {"name", garment.m_name}, {"author", garment.m_author}, {"licence", garment.m_licence}};
}

struct ShapeBody {
    std::string m_target;
    Character::RestBody m_body;
    Character::CharacterMesh m_bodyMesh;
    Character::Skeleton m_skeleton;
};

struct ShapeSlider {
    std::string m_parameter;
    double m_value = 0.5;
    std::optional<std::size_t> m_raise;
    std::optional<std::size_t> m_lower;
};

struct Variant {
    std::string m_name;
    double m_melanin = 0.0;
    double m_hemoglobin = 0.0;
    std::vector<std::string> m_clothing;
    std::map<std::string, std::array<double, 3>> m_colours;
    std::size_t m_skinTint = 0;
    std::size_t m_outfit = 0;
    std::size_t m_hairStyle = 0;
};

struct SharedBuild {
    Character::RestBody m_body;
    Character::CharacterMesh m_bodyMesh;
    Character::Skeleton m_skeleton;
    Physics::Ragdoll m_ragdoll;
    std::vector<Surface::SkinDecal> m_decals;
    std::vector<Gltf::CharacterAnimation> m_animations;
    std::vector<ClipRecord> m_clips;
    std::vector<std::string> m_warnings;
    std::vector<ShapeSlider> m_sliders;
    std::vector<ShapeBody> m_shapes;
};

std::vector<Variant> variantsOf(const Character::CharacterSpec& spec) {
    const std::vector<Character::SkinTintSpec> noTints;
    const std::vector<Character::OutfitSpec> noOutfits;
    const std::vector<Character::SkinTintSpec>& tints = spec.m_creator ? spec.m_creator->m_skinTints : noTints;
    const std::vector<Character::OutfitSpec>& outfits = spec.m_creator ? spec.m_creator->m_outfits : noOutfits;
    const std::vector<Character::HairStyleSpec> noHairStyles;
    const std::vector<Character::HairStyleSpec>& hairStyles =
        spec.m_creator ? spec.m_creator->m_hairStyles : noHairStyles;
    std::vector<Variant> variants;
    for (std::size_t tint = 0; tint < std::max<std::size_t>(tints.size(), 1); ++tint) {
        for (std::size_t outfit = 0; outfit < std::max<std::size_t>(outfits.size(), 1); ++outfit) {
            for (std::size_t hairStyle = 0; hairStyle < std::max<std::size_t>(hairStyles.size(), 1); ++hairStyle) {
                Variant variant;
                variant.m_name = spec.m_name;
                variant.m_melanin = spec.m_skin.m_melanin;
                variant.m_hemoglobin = spec.m_skin.m_hemoglobin;
                variant.m_clothing = spec.m_clothing;
                variant.m_skinTint = tint;
                variant.m_outfit = outfit;
                if (!tints.empty()) {
                    variant.m_name += "-" + tints[tint].m_name;
                    variant.m_melanin = tints[tint].m_melanin;
                    variant.m_hemoglobin = tints[tint].m_hemoglobin;
                }
                if (!outfits.empty()) {
                    variant.m_name += "-" + outfits[outfit].m_name;
                    variant.m_clothing = outfits[outfit].m_clothing;
                    variant.m_colours = outfits[outfit].m_colours;
                }
                variant.m_hairStyle = hairStyle;
                if (!hairStyles.empty()) {
                    variant.m_name += "-" + hairStyles[hairStyle].m_name;
                    variant.m_clothing.insert(
                        variant.m_clothing.end(),
                        hairStyles[hairStyle].m_clothing.begin(),
                        hairStyles[hairStyle].m_clothing.end());
                }
                variants.push_back(std::move(variant));
            }
        }
    }
    return variants;
}

ToolResult<std::vector<Surface::Garment>> dressIn(const Variant& variant, const Surface::Wardrobe* wardrobe) {
    using Result = ToolResult<std::vector<Surface::Garment>>;
    std::vector<Surface::Garment> garments;
    for (const std::string& id : variant.m_clothing) {
        const Surface::Garment* garment = wardrobe == nullptr ? nullptr : wardrobe->find(id);
        if (garment == nullptr) {
            return Common::toolFailure<std::vector<Surface::Garment>>(
                ToolErrorCode::INVALID_ARGUMENT,
                wardrobe == nullptr ? "clothing " + id + " needs a wardrobe"
                                    : "clothing " + id + " is not in the wardrobe");
        }
        garments.push_back(*garment);
        const auto colour = variant.m_colours.find(id);
        if (colour == variant.m_colours.end()) {
            continue;
        }
        if (garment->m_texture) {
            return Common::toolFailure<std::vector<Surface::Garment>>(
                ToolErrorCode::INVALID_ARGUMENT,
                "creator colours " + id + " in " + variant.m_name + ", but the garment is textured");
        }
        garments.back().m_colour = {
            static_cast<float>(colour->second[0]),
            static_cast<float>(colour->second[1]),
            static_cast<float>(colour->second[2]),
            1.0f};
    }
    return Result::success(std::move(garments));
}

ToolResult<void>
fitClips(const std::vector<Motion::MotionClip>& clips, const Character::Skeleton& skeleton, SharedBuild& shared) {
    for (const Motion::MotionClip& clip : clips) {
        ToolResult<Motion::FittedClip> fitted = Motion::fitClip(clip, skeleton);
        if (!fitted) {
            return Common::toolFailure<void>(
                fitted.error().m_code, "clip " + clip.m_name + ": " + fitted.error().m_message);
        }
        const Motion::FootSlide slide = Motion::measureFootSlide(fitted.value(), skeleton);
        const std::size_t frames = Motion::frameCount(fitted.value());
        shared.m_clips.push_back(ClipRecord{
            .m_name = clip.m_name,
            .m_source = clip.m_provenance.m_source,
            .m_take = clip.m_provenance.m_take,
            .m_licence = clip.m_provenance.m_licence,
            .m_attribution = clip.m_provenance.m_attribution,
            .m_frames = static_cast<std::uint32_t>(frames),
            .m_seconds = frames < 2 ? 0.0 : static_cast<double>(frames - 1) * clip.m_frameSeconds,
            .m_footDrift = slide.m_maximumDrift});
        if (slide.m_maximumDrift > FOOT_DRIFT_WARNING) {
            shared.m_warnings.push_back(
                "clip " + clip.m_name + " lets a pinned foot drift " +
                std::to_string(static_cast<int>(slide.m_maximumDrift * 1000.0)) +
                " mm, because the leg cannot reach where the foot landed");
        }
        shared.m_animations.push_back(Motion::toCharacterAnimation(fitted.value()));
    }
    return ToolResult<void>::success();
}

ToolResult<ShapeBody> shapeBody(
    const Character::AnnyModel& model,
    const Character::CharacterSpec& spec,
    const Character::RigReduction& reduction,
    const SharedBuild& shared,
    const std::string& parameter,
    double value,
    std::string target) {
    const Character::Phenotype phenotype = Character::withPhenotypeValue(spec.m_phenotype, parameter, value);
    const std::vector<std::string> ignored = Character::ignoredPhenotypes(model, phenotype);
    if (std::ranges::find(ignored, parameter) != ignored.end()) {
        return Common::toolFailure<ShapeBody>(
            ToolErrorCode::INVALID_ARGUMENT,
            "creator.shape names " + parameter + ", which this Anny model holds at 0.5");
    }
    ShapeBody shape;
    shape.m_target = std::move(target);
    shape.m_body = Character::toGltfFrame(Character::evaluateRestBody(model, phenotype));
    shape.m_bodyMesh = Character::buildBodyMesh(model, shape.m_body, reduction);
    shape.m_skeleton = Character::buildSkeleton(model, shape.m_body, reduction);
    if (shape.m_bodyMesh.m_vertices.size() != shared.m_bodyMesh.m_vertices.size() ||
        shape.m_skeleton.m_names != shared.m_skeleton.m_names) {
        return Common::toolFailure<ShapeBody>(
            ToolErrorCode::INVALID_DATA, "the body at " + shape.m_target + " does not match the spec's body");
    }
    return ToolResult<ShapeBody>::success(std::move(shape));
}

ToolResult<void> addShapeBodies(
    const Character::AnnyModel& model,
    const Character::CharacterSpec& spec,
    const Character::RigReduction& reduction,
    SharedBuild& shared) {
    if (!spec.m_creator) {
        return ToolResult<void>::success();
    }
    for (const Character::ShapeParameterSpec& parameter : spec.m_creator->m_shape) {
        const double value = Character::phenotypeValue(spec.m_phenotype, parameter.m_name);
        ShapeSlider slider{
            .m_parameter = parameter.m_name,
            .m_value = (value - parameter.m_range[0]) / (parameter.m_range[1] - parameter.m_range[0]),
            .m_raise = std::nullopt,
            .m_lower = std::nullopt};
        for (const bool raise : {true, false}) {
            const double end = parameter.m_range[raise ? 1 : 0];
            if (value == end) {
                continue;
            }
            ToolResult<ShapeBody> shape = shapeBody(
                model,
                spec,
                reduction,
                shared,
                parameter.m_name,
                end,
                parameter.m_name + std::string(raise ? RAISE_SUFFIX : LOWER_SUFFIX));
            if (!shape) {
                return ToolResult<void>::failure(shape.error());
            }
            (raise ? slider.m_raise : slider.m_lower) = shared.m_shapes.size();
            shared.m_shapes.push_back(std::move(shape.value()));
        }
        shared.m_sliders.push_back(std::move(slider));
    }
    return ToolResult<void>::success();
}

ToolResult<SharedBuild> buildShared(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory) {
    using Result = ToolResult<SharedBuild>;
    ToolResult<std::vector<Surface::SkinDecal>> decals = loadDecals(spec.m_skin, specDirectory);
    if (!decals) {
        return Result::failure(decals.error());
    }
    ToolResult<std::vector<Motion::MotionClip>> clips = loadClips(spec, model, specDirectory);
    if (!clips) {
        return Result::failure(clips.error());
    }
    SharedBuild shared;
    shared.m_decals = std::move(decals.value());
    for (const std::string& ignored : Character::ignoredPhenotypes(model, spec.m_phenotype)) {
        shared.m_warnings.push_back(
            "body.phenotype." + ignored + " was held at 0.5 because this Anny model does not let it be set");
    }
    shared.m_body = Character::toGltfFrame(Character::evaluateRestBody(model, spec.m_phenotype));
    ToolResult<Character::RigReduction> reduction =
        Character::reduceRig(model.boneLabels(), model.boneParents(), spec.m_rig);
    if (!reduction) {
        return Result::failure(reduction.error());
    }
    shared.m_bodyMesh = Character::buildBodyMesh(model, shared.m_body, reduction.value());
    shared.m_skeleton = Character::buildSkeleton(model, shared.m_body, reduction.value());
    ToolResult<Physics::Ragdoll> ragdoll = Physics::fitRagdoll(
        shared.m_skeleton, shared.m_bodyMesh, spec.m_ragdoll.m_profile, Character::resolvedJointLimits(spec));
    if (!ragdoll) {
        return Result::failure(ragdoll.error());
    }
    shared.m_ragdoll = std::move(ragdoll.value());
    if (ToolResult<void> fitted = fitClips(clips.value(), shared.m_skeleton, shared); !fitted) {
        return Result::failure(fitted.error());
    }
    if (ToolResult<void> shapes = addShapeBodies(model, spec, reduction.value(), shared); !shapes) {
        return Result::failure(shapes.error());
    }
    return Result::success(std::move(shared));
}

std::vector<Common::Vec3d> headMoves(const Character::Skeleton& base, const Character::Skeleton& shaped) {
    std::vector<Common::Vec3d> moves(base.m_restPoses.size());
    for (std::size_t bone = 0; bone < moves.size(); ++bone) {
        moves[bone] = shaped.m_restPoses[bone].translation - base.m_restPoses[bone].translation;
    }
    return moves;
}

std::vector<Common::Vec3d> boneOffsets(const Character::Skeleton& base, const std::vector<Common::Vec3d>& moves) {
    std::vector<Common::Vec3d> offsets(moves.size());
    for (std::size_t bone = 0; bone < moves.size(); ++bone) {
        const std::int32_t parent = base.m_parents[bone];
        offsets[bone] = parent < 0 ? moves[bone]
                                   : Common::transpose(base.m_restPoses[static_cast<std::size_t>(parent)].rotation) *
                                         (moves[bone] - moves[static_cast<std::size_t>(parent)]);
    }
    return offsets;
}

std::array<float, 3> toFloats(const Common::Vec3d& value) {
    return {static_cast<float>(value.x), static_cast<float>(value.y), static_cast<float>(value.z)};
}

Common::Vec3d toVec(const std::array<float, 3>& value) {
    return Common::Vec3d{value[0], value[1], value[2]};
}

Surface::SwayRig swayHair(
    std::span<const Surface::Garment* const> worn,
    const Surface::SurfacedMesh& dressed,
    const std::vector<std::uint32_t>& dressedVertices,
    Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh) {
    std::vector<Surface::SwaySurface> surfaces;
    for (std::size_t index = 0; index < worn.size(); ++index) {
        if (worn[index]->m_swayStiffness) {
            surfaces.push_back(Surface::SwaySurface{
                .m_surface = static_cast<std::uint32_t>(index) + 1,
                .m_name = worn[index]->m_id,
                .m_stiffness = *worn[index]->m_swayStiffness});
        }
    }
    if (surfaces.empty()) {
        return {};
    }
    std::vector<std::uint32_t> vertexSurfaces;
    vertexSurfaces.reserve(dressedVertices.size());
    for (const std::uint32_t dressedVertex : dressedVertices) {
        vertexSurfaces.push_back(dressed.m_vertexSurfaces[dressedVertex]);
    }
    return Surface::addSwayChains(skeleton, mesh, vertexSurfaces, surfaces);
}

nlohmann::json pointJson(const Common::Vec3d& point) {
    return nlohmann::json::array({point.x, point.y, point.z});
}

void addSpringChains(const Surface::SwayRig& sway, Gltf::CharacterAsset& asset) {
    for (const Surface::SwayChain& chain : sway.m_chains) {
        asset.m_boneExtras[chain.m_root][SPRING_CHAIN_KEY] =
            nlohmann::json{{"stiffness", chain.m_stiffness}, {"drag", SWAY_DRAG}};
    }
    for (const Surface::SwayCollider& collider : sway.m_colliders) {
        nlohmann::json shape =
            collider.m_start == collider.m_end
                ? nlohmann::json{{"shape", "sphere"}, {"center", pointJson(collider.m_start)}}
                : nlohmann::json{
                      {"shape", "capsule"}, {"start", pointJson(collider.m_start)}, {"end", pointJson(collider.m_end)}};
        shape["radius"] = collider.m_radius;
        nlohmann::json& colliders = asset.m_boneExtras[collider.m_bone][SPRING_COLLIDERS_KEY];
        if (colliders.is_null()) {
            colliders = nlohmann::json::array();
        }
        colliders.push_back(std::move(shape));
    }
}

std::vector<Common::Vec3d>
followedMoves(const Character::Skeleton& skeleton, const Character::Skeleton& base, const Character::Skeleton& shaped) {
    std::vector<Common::Vec3d> moves = headMoves(base, shaped);
    moves.resize(skeleton.m_names.size());
    for (std::size_t bone = base.m_names.size(); bone < moves.size(); ++bone) {
        moves[bone] = moves[static_cast<std::size_t>(skeleton.m_parents[bone])];
    }
    return moves;
}

ToolResult<std::vector<Gltf::MorphTarget>> morphTargets(
    const Character::AnnyModel& model,
    const SharedBuild& shared,
    const Character::Skeleton& skeleton,
    std::span<const Surface::Garment* const> garments,
    const Surface::SurfacedMesh& dressed,
    const std::vector<std::uint32_t>& dressedVertices,
    const Character::CharacterMesh& mesh) {
    using Result = ToolResult<std::vector<Gltf::MorphTarget>>;
    std::vector<Gltf::MorphTarget> targets;
    for (const ShapeBody& shape : shared.m_shapes) {
        ToolResult<Surface::SurfacedMesh> reshaped =
            Surface::dressBody(model, shape.m_body, shape.m_bodyMesh, garments);
        if (!reshaped) {
            return Result::failure(reshaped.error());
        }
        if (reshaped.value().m_mesh.m_vertices.size() != dressed.m_mesh.m_vertices.size()) {
            return Common::toolFailure<std::vector<Gltf::MorphTarget>>(
                ToolErrorCode::INVALID_DATA, "the body dressed at " + shape.m_target + " has other vertices");
        }
        const std::vector<Common::Vec3d> moves = followedMoves(skeleton, shared.m_skeleton, shape.m_skeleton);
        Gltf::MorphTarget target{.m_name = shape.m_target, .m_positions = {}, .m_normals = {}};
        target.m_positions.reserve(mesh.m_vertices.size());
        target.m_normals.reserve(mesh.m_vertices.size());
        for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
            const Character::MeshVertex& kept = mesh.m_vertices[vertex];
            const Character::MeshVertex& base = dressed.m_mesh.m_vertices[dressedVertices[vertex]];
            const Character::MeshVertex& moved = reshaped.value().m_mesh.m_vertices[dressedVertices[vertex]];
            Common::Vec3d skinned{};
            for (std::size_t influence = 0; influence < kept.m_joints.size(); ++influence) {
                const std::uint32_t bone = skeleton.m_joints[kept.m_joints[influence]];
                skinned = skinned + static_cast<double>(kept.m_weights[influence]) * moves[bone];
            }
            target.m_positions.push_back(toFloats(toVec(moved.m_position) - toVec(base.m_position) - skinned));
            target.m_normals.push_back(toFloats(toVec(moved.m_normal) - toVec(base.m_normal)));
        }
        targets.push_back(std::move(target));
    }
    return Result::success(std::move(targets));
}

nlohmann::json arrayOf(std::string_view type, nlohmann::json values) {
    return nlohmann::json{{"arrayOf", type}, {"values", std::move(values)}};
}

nlohmann::json shapeComponent(const SharedBuild& shared) {
    nlohmann::json parameters = nlohmann::json::array();
    nlohmann::json values = nlohmann::json::array();
    nlohmann::json raise = nlohmann::json::array();
    nlohmann::json lower = nlohmann::json::array();
    for (const ShapeSlider& slider : shared.m_sliders) {
        parameters.push_back(slider.m_parameter);
        values.push_back(slider.m_value);
        raise.push_back(slider.m_raise ? shared.m_shapes[*slider.m_raise].m_target : std::string());
        lower.push_back(slider.m_lower ? shared.m_shapes[*slider.m_lower].m_target : std::string());
    }
    return nlohmann::json{
        {"parameters", arrayOf("string", std::move(parameters))},
        {"values", arrayOf("number", std::move(values))},
        {"raiseTargets", arrayOf("string", std::move(raise))},
        {"lowerTargets", arrayOf("string", std::move(lower))}};
}

void addBoneShapes(const SharedBuild& shared, Gltf::CharacterAsset& asset) {
    const std::size_t bones = shared.m_skeleton.m_names.size();
    std::vector<nlohmann::json> targets(bones, nlohmann::json::array());
    std::vector<nlohmann::json> offsets(bones, nlohmann::json::array());
    for (const ShapeBody& shape : shared.m_shapes) {
        const std::vector<Common::Vec3d> moved =
            boneOffsets(shared.m_skeleton, headMoves(shared.m_skeleton, shape.m_skeleton));
        for (std::size_t bone = 0; bone < bones; ++bone) {
            if (Common::length(moved[bone]) > SMALLEST_BONE_OFFSET) {
                targets[bone].push_back(shape.m_target);
                offsets[bone].push_back(toFloats(moved[bone]));
            }
        }
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        if (!targets[bone].empty()) {
            asset.m_boneExtras[static_cast<std::uint32_t>(bone)][Physics::COMPONENTS_EXTRA][BONE_SHAPE_COMPONENT] =
                nlohmann::json{
                    {"targets", arrayOf("string", std::move(targets[bone]))},
                    {"offsets", arrayOf("vec3", std::move(offsets[bone]))}};
        }
    }
}

nlohmann::json creatorKitComponent(
    const Character::CharacterSpec& spec,
    const std::vector<Variant>& variants,
    const Variant& variant) {
    nlohmann::json tints = nlohmann::json::array();
    nlohmann::json tintLabels = nlohmann::json::array();
    for (const Character::SkinTintSpec& tint : spec.m_creator->m_skinTints) {
        tints.push_back(tint.m_name);
        tintLabels.push_back(tint.m_label);
    }
    nlohmann::json outfits = nlohmann::json::array();
    nlohmann::json outfitLabels = nlohmann::json::array();
    for (const Character::OutfitSpec& outfit : spec.m_creator->m_outfits) {
        outfits.push_back(outfit.m_name);
        outfitLabels.push_back(outfit.m_label);
    }
    nlohmann::json hairStyles = nlohmann::json::array();
    nlohmann::json hairStyleLabels = nlohmann::json::array();
    for (const Character::HairStyleSpec& hairStyle : spec.m_creator->m_hairStyles) {
        hairStyles.push_back(hairStyle.m_name);
        hairStyleLabels.push_back(hairStyle.m_label);
    }
    nlohmann::json names = nlohmann::json::array();
    for (const Variant& other : variants) {
        names.push_back(other.m_name);
    }
    return nlohmann::json{
        {"character", spec.m_name},
        {"skinTints", arrayOf("string", std::move(tints))},
        {"skinTintLabels", arrayOf("string", std::move(tintLabels))},
        {"outfits", arrayOf("string", std::move(outfits))},
        {"outfitLabels", arrayOf("string", std::move(outfitLabels))},
        {"hairStyles", arrayOf("string", std::move(hairStyles))},
        {"hairStyleLabels", arrayOf("string", std::move(hairStyleLabels))},
        {"variants", arrayOf("string", std::move(names))},
        {"skinTint", variant.m_skinTint},
        {"outfit", variant.m_outfit},
        {"hairStyle", variant.m_hairStyle}};
}

ToolResult<BuiltCharacter> buildVariant(
    const Character::CharacterSpec& spec,
    const std::vector<Variant>& variants,
    const Variant& variant,
    const BuildResources& resources,
    const SharedBuild& shared) {
    using Result = ToolResult<BuiltCharacter>;
    const Character::AnnyModel& model = *resources.m_model;
    ToolResult<std::vector<Surface::Garment>> garments = dressIn(variant, resources.m_wardrobe);
    if (!garments) {
        return Result::failure(garments.error());
    }
    std::vector<const Surface::Garment*> worn;
    for (const Surface::Garment& garment : garments.value()) {
        worn.push_back(&garment);
    }

    BuiltCharacter built;
    BuildReport& report = built.m_report;
    report.m_name = variant.m_name;
    report.m_warnings = shared.m_warnings;
    report.m_clips = shared.m_clips;

    ToolResult<Surface::SurfacedMesh> dressed = Surface::dressBody(model, shared.m_body, shared.m_bodyMesh, worn);
    if (!dressed) {
        return Result::failure(dressed.error());
    }
    const Surface::BudgetedMesh budgeted = Surface::fitTriangleBudget(dressed.value(), spec.m_lod.m_lod0Triangles);
    if (!budgeted.m_withinBudget) {
        report.m_warnings.push_back(
            "lod.lod0Triangles could not be met without tearing seams; the mesh keeps " +
            std::to_string(budgeted.m_mesh.m_mesh.m_indices.size() / 3) + " triangles");
    }

    std::vector<std::uint32_t> cutoutSurfaces;
    for (std::size_t index = 0; index < worn.size(); ++index) {
        if (worn[index]->m_cutout) {
            cutoutSurfaces.push_back(static_cast<std::uint32_t>(index) + 1);
        }
    }
    const Surface::SplitMesh split = Surface::splitSurfaces(budgeted.m_mesh, cutoutSurfaces);
    const std::vector<float> densities = atlasDensities(split.m_rest, shared.m_skeleton, worn);
    ToolResult<Surface::AtlasedMesh> atlas =
        Surface::packAtlas(split.m_rest, densities, spec.m_textureSize, ATLAS_PADDING);
    if (!atlas) {
        return Result::failure(atlas.error());
    }
    const Surface::SkinLayers layers{
        .m_melanin = variant.m_melanin,
        .m_hemoglobin = variant.m_hemoglobin,
        .m_pores = spec.m_skin.m_pores,
        .m_mottling = spec.m_skin.m_mottling,
        .m_wrinkles = spec.m_skin.m_wrinkles.value_or(wrinklesForAge(model, spec.m_phenotype.m_age)),
        .m_roughness = spec.m_skin.m_roughness};
    ToolResult<std::unique_ptr<Surface::SkinShader>> skin = Surface::SkinShader::create(
        layers,
        *resources.m_skinRegions,
        shared.m_decals,
        Surface::SkinRelief{.m_face = resources.m_faceRelief, .m_pores = resources.m_skinPores},
        nameSeed(spec.m_name),
        Surface::metresPerTextureUnit(shared.m_bodyMesh));
    if (!skin) {
        return Result::failure(skin.error());
    }
    std::vector<std::unique_ptr<Surface::GarmentShader>> garmentShaders;
    std::vector<const Surface::SurfaceShader*> shaders{skin.value().get()};
    for (const Surface::Garment* garment : worn) {
        garmentShaders.push_back(std::make_unique<Surface::GarmentShader>(*garment));
        shaders.push_back(garmentShaders.back().get());
        report.m_garments.push_back(GarmentRecord{
            .m_id = garment->m_id,
            .m_name = garment->m_name,
            .m_author = garment->m_author,
            .m_licence = garment->m_licence});
    }
    const Surface::AtlasMaps maps = Surface::bakeAtlas(atlas.value(), shaders, ATLAS_PADDING);

    Character::CharacterMesh mesh = std::move(atlas.value().m_mesh);
    std::vector<std::uint32_t> dressedVertices;
    dressedVertices.reserve(atlas.value().m_sourceVertices.size());
    for (const std::uint32_t restVertex : atlas.value().m_sourceVertices) {
        dressedVertices.push_back(budgeted.m_sourceVertices[split.m_restSourceVertices[restVertex]]);
    }
    std::vector<std::vector<std::uint32_t>> partIndices;
    for (const Surface::SurfacePart& part : split.m_parts) {
        const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
        for (const std::uint32_t budgetedVertex : part.m_sourceVertices) {
            mesh.m_vertices.push_back(budgeted.m_mesh.m_mesh.m_vertices[budgetedVertex]);
            dressedVertices.push_back(budgeted.m_sourceVertices[budgetedVertex]);
        }
        std::vector<std::uint32_t>& indices = partIndices.emplace_back();
        for (const std::uint32_t index : part.m_indices) {
            indices.push_back(first + index);
        }
    }
    Character::Skeleton skeleton = shared.m_skeleton;
    const Surface::SwayRig sway = swayHair(worn, dressed.value(), dressedVertices, skeleton, mesh);
    ToolResult<std::vector<Gltf::MorphTarget>> targets =
        morphTargets(model, shared, skeleton, worn, dressed.value(), dressedVertices, mesh);
    if (!targets) {
        return Result::failure(targets.error());
    }

    Gltf::CharacterAsset& asset = built.m_asset;
    asset.m_name = variant.m_name;
    asset.m_skeleton = std::move(skeleton);
    asset.m_animations = shared.m_animations;
    addSpringChains(sway, asset);
    for (const Physics::RagdollBody& ragdollBody : shared.m_ragdoll.m_bodies) {
        asset.m_boneExtras[ragdollBody.m_bone][Physics::COMPONENTS_EXTRA] =
            Physics::ragdollComponents(shared.m_ragdoll, ragdollBody);
    }
    asset.m_mesh = std::move(mesh);
    asset.m_morphTargets = std::move(targets.value());
    if (!shared.m_sliders.empty()) {
        addBoneShapes(shared, asset);
        asset.m_rootExtras[Physics::COMPONENTS_EXTRA][SHAPE_COMPONENT] = shapeComponent(shared);
    }
    if (spec.m_creator) {
        asset.m_rootExtras[Physics::COMPONENTS_EXTRA][CREATOR_KIT_COMPONENT] =
            creatorKitComponent(spec, variants, variant);
    }
    ToolResult<Gltf::PngImage> baseColour = png(variant.m_name + "_baseColor", maps.m_baseColour);
    ToolResult<Gltf::PngImage> normal = png(variant.m_name + "_normal", maps.m_normal);
    ToolResult<Gltf::PngImage> occlusionRoughness =
        png(variant.m_name + "_occlusionRoughness", maps.m_occlusionRoughness);
    for (ToolResult<Gltf::PngImage>* image : {&baseColour, &normal, &occlusionRoughness}) {
        if (!*image) {
            return Result::failure(image->error());
        }
        asset.m_images.push_back(std::move(image->value()));
    }
    asset.m_material.m_name = variant.m_name + "_material";
    asset.m_material.m_baseColorImage = 0;
    asset.m_material.m_normalImage = 1;
    asset.m_material.m_metallicRoughnessImage = 2;
    asset.m_material.m_occlusionImage = 2;
    for (std::size_t part = 0; part < split.m_parts.size(); ++part) {
        const Surface::Garment& garment = *worn[split.m_parts[part].m_surface - 1];
        ToolResult<Gltf::CharacterMaterial> material =
            cutoutMaterial(variant.m_name + "_" + garment.m_id, garment, asset.m_images);
        if (!material) {
            return Result::failure(material.error());
        }
        asset.m_parts.push_back(
            Gltf::CharacterPart{.m_indices = std::move(partIndices[part]), .m_material = std::move(material.value())});
    }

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
    std::size_t triangleCorners = asset.m_mesh.m_indices.size();
    for (const Gltf::CharacterPart& part : asset.m_parts) {
        triangleCorners += part.m_indices.size();
    }
    report.m_triangles = static_cast<std::uint32_t>(triangleCorners / 3);
    report.m_triangleBudget = spec.m_lod.m_lod0Triangles;
    report.m_bones = static_cast<std::uint32_t>(asset.m_skeleton.m_names.size());
    report.m_skinJoints = static_cast<std::uint32_t>(asset.m_skeleton.m_joints.size());
    report.m_textureSize = spec.m_textureSize;
    report.m_ragdollBodies = static_cast<std::uint32_t>(shared.m_ragdoll.m_bodies.size());
    report.m_mass = shared.m_ragdoll.m_mass;
    report.m_morphTargets = static_cast<std::uint32_t>(asset.m_morphTargets.size());
    return Result::success(std::move(built));
}

}  // namespace

ToolResult<std::vector<BuiltCharacter>> buildCharacters(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory) {
    using Result = ToolResult<std::vector<BuiltCharacter>>;
    if (resources.m_model == nullptr || resources.m_skinRegions == nullptr) {
        return Common::toolFailure<std::vector<BuiltCharacter>>(
            ToolErrorCode::INVALID_ARGUMENT, "a build needs the Anny model and its skin region image");
    }
    const Character::AnnyModel& model = *resources.m_model;
    if (!spec.m_skin.m_wrinkles && !hasAgeAnchors(model)) {
        return Common::toolFailure<std::vector<BuiltCharacter>>(
            ToolErrorCode::INVALID_DATA, "the Anny model has no young and old age anchors to derive wrinkles from");
    }
    ToolResult<SharedBuild> shared = buildShared(spec, model, specDirectory);
    if (!shared) {
        return Result::failure(shared.error());
    }
    std::vector<BuiltCharacter> characters;
    const std::vector<Variant> variants = variantsOf(spec);
    for (const Variant& variant : variants) {
        ToolResult<BuiltCharacter> built = buildVariant(spec, variants, variant, resources, shared.value());
        if (!built) {
            return Result::failure(built.error());
        }
        characters.push_back(std::move(built.value()));
    }
    return Result::success(std::move(characters));
}

ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory) {
    ToolResult<std::vector<BuiltCharacter>> characters = buildCharacters(spec, resources, specDirectory);
    if (!characters) {
        return ToolResult<BuiltCharacter>::failure(characters.error());
    }
    if (characters.value().size() != 1) {
        return Common::toolFailure<BuiltCharacter>(
            ToolErrorCode::INVALID_ARGUMENT,
            "the creator offers " + std::to_string(characters.value().size()) +
                " characters, which buildCharacters builds");
    }
    return ToolResult<BuiltCharacter>::success(std::move(characters.value().front()));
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
        {"morphTargets", report.m_morphTargets},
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
