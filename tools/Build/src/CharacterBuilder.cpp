#include "MakersDozen/Tools/Build/CharacterBuilder.h"

#include <algorithm>
#include <array>
#include <cmath>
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
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/KeyReduction.h"
#include "MakersDozen/Tools/Motion/KeyedClip.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"
#include "MakersDozen/Tools/Surface/Atlas.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"
#include "MakersDozen/Tools/Surface/DetailMaps.h"
#include "MakersDozen/Tools/Surface/GarmentShader.h"
#include "MakersDozen/Tools/Surface/HairCards.h"
#include "MakersDozen/Tools/Surface/HiddenSurfaces.h"
#include "MakersDozen/Tools/Surface/MeshParts.h"
#include "MakersDozen/Tools/Surface/SkinScattering.h"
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
constexpr std::size_t MAX_HIDDEN_PARTS = 64;
constexpr Surface::ScatteringScales SCATTERING_SCALES{.m_unitRadius = 0.004, .m_fullThickness = 0.02};
constexpr float SKIN_CURVATURE = 0.25f;
constexpr std::uint32_t SKIN_MAP_SHRINK = 2;
constexpr float CARD_SPECULAR = 0.35f;
constexpr float CARD_PRIMARY_SHARE = 0.6f;
constexpr float CARD_SHIFT_SCALE = 0.3f;
constexpr float UNDER_CARD_SHARE = 0.85f;
constexpr float UNDER_CARD_SPECULAR = 0.2f;
constexpr double UNDER_CARDS_PER_SQUARE_METRE = 10000.0;
constexpr double UNDER_CARD_LENGTH_SHARE = 0.75;
constexpr double UNDER_CARD_ROOT_WIDTH = 0.008;
constexpr double UNDER_CARD_TIP_WIDTH = 0.004;
constexpr std::uint32_t UNDER_CARD_SEGMENTS = 3;
constexpr double UNDER_CARD_LIFT = 0.001;
constexpr double OUTER_CARDS_PER_SQUARE_METRE = 6000.0;
constexpr double OUTER_CARD_ROOT_WIDTH = 0.005;
constexpr double OUTER_CARD_TIP_WIDTH = 0.0015;
constexpr std::uint32_t OUTER_CARD_SEGMENTS = 4;
constexpr double OUTER_CARD_LIFT = 0.004;
constexpr std::uint32_t DEFAULT_GUIDES = 16;
constexpr double SCALP_REACH = 0.04;
constexpr std::uint32_t SCALP_SOFTENING = 3;
constexpr float SCALP_SHARE = 0.6f;
constexpr float UNDERCOAT_SHARE = 0.6f;
constexpr float UNDERCOAT_ROUGHNESS = 0.8f;
constexpr std::uint32_t CARD_TILE_LENGTH = 512;
constexpr std::uint32_t CARD_TILE_WIDTH = 256;
constexpr std::uint32_t CARD_TILE_STRANDS = 20;
constexpr float OPAQUE_ALPHA = 0.5f;
constexpr std::uint32_t WEAVE_SIZE = 256;
constexpr std::uint32_t WEAVE_THREADS = 16;
constexpr float WEAVE_DEPTH = 0.25f;
constexpr double WEAVE_TILE_METRES = 0.016;
constexpr float WEAVE_STRENGTH = 0.6f;
constexpr float WEAVE_FADE_START_METRES = 0.4f;
constexpr float WEAVE_FADE_END_METRES = 1.2f;
constexpr float SHEEN_SHARE = 0.6f;
constexpr float SHEEN_ROUGHNESS = 0.5f;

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
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory,
    const BuildOptions& options) {
    std::vector<Motion::MotionClip> clips;
    for (const std::string& path : spec.m_clips) {
        ToolResult<Motion::MotionClip> clip = loadClip(specDirectory / path, model);
        if (!clip) {
            return Common::toolFailure<std::vector<Motion::MotionClip>>(
                clip.error().m_code, "clip " + path + ": " + clip.error().m_message);
        }
        if (std::ranges::any_of(
                clips, [&](const Motion::MotionClip& other) { return other.m_name == clip.value().m_name; })) {
            return Common::toolFailure<std::vector<Motion::MotionClip>>(
                ToolErrorCode::INVALID_ARGUMENT, "clip " + path + " repeats the name " + clip.value().m_name);
        }
        const std::string& terms = clip.value().m_provenance.m_terms;
        if (options.m_release && !terms.empty() && terms != Motion::RELEASE_TERMS) {
            return Common::toolFailure<std::vector<Motion::MotionClip>>(
                ToolErrorCode::INVALID_ARGUMENT,
                "clip " + clip.value().m_name + " (" + path + ") may not be released: its terms are '" + terms + "'");
        }
        clips.push_back(std::move(clip.value()));
    }
    return ToolResult<std::vector<Motion::MotionClip>>::success(std::move(clips));
}

nlohmann::json clipJson(const ClipRecord& clip) {
    nlohmann::json json{
        {"name", clip.m_name},
        {"source", clip.m_source},
        {"take", clip.m_take},
        {"licence", clip.m_licence},
        {"attribution", clip.m_attribution},
        {"frames", clip.m_frames},
        {"seconds", clip.m_seconds},
        {"footDrift", clip.m_footDrift}};
    if (!clip.m_terms.empty()) {
        json["terms"] = clip.m_terms;
    }
    return json;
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

std::array<float, 3> meanColour(const Surface::Garment& garment) {
    std::array<float, 3> colour{};
    if (!garment.m_texture) {
        for (std::size_t channel = 0; channel < COLOUR_CHANNELS; ++channel) {
            colour[channel] = Surface::srgbToLinear(garment.m_colour[channel]);
        }
        return colour;
    }
    double weight = 0.0;
    std::array<double, 3> sum{};
    const Surface::RgbaImage& texture = *garment.m_texture;
    for (std::uint32_t y = 0; y < texture.m_height; ++y) {
        for (std::uint32_t x = 0; x < texture.m_width; ++x) {
            const Surface::Colour texel = Surface::pixel(texture, x, y);
            if (texel[3] < OPAQUE_ALPHA) {
                continue;
            }
            for (std::size_t channel = 0; channel < COLOUR_CHANNELS; ++channel) {
                sum[channel] += Surface::srgbToLinear(texel[channel]);
            }
            weight += 1.0;
        }
    }
    for (std::size_t channel = 0; channel < COLOUR_CHANNELS && weight > 0.0; ++channel) {
        colour[channel] = static_cast<float>(sum[channel] / weight);
    }
    return colour;
}

double metresPerTextureUnit(const Character::CharacterMesh& mesh, std::span<const std::uint32_t> indices) {
    double worldArea = 0.0;
    double textureArea = 0.0;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += 3) {
        const Character::MeshVertex& a = mesh.m_vertices[indices[corner]];
        const Character::MeshVertex& b = mesh.m_vertices[indices[corner + 1]];
        const Character::MeshVertex& c = mesh.m_vertices[indices[corner + 2]];
        const Common::Vec3d ab{
            b.m_position[0] - a.m_position[0], b.m_position[1] - a.m_position[1], b.m_position[2] - a.m_position[2]};
        const Common::Vec3d ac{
            c.m_position[0] - a.m_position[0], c.m_position[1] - a.m_position[1], c.m_position[2] - a.m_position[2]};
        worldArea += 0.5 * Common::length(Common::cross(ab, ac));
        textureArea += 0.5 * std::abs(
                                 (b.m_uv[0] - a.m_uv[0]) * (c.m_uv[1] - a.m_uv[1]) -
                                 (c.m_uv[0] - a.m_uv[0]) * (b.m_uv[1] - a.m_uv[1]));
    }
    return textureArea > 0.0 ? std::sqrt(worldArea / textureArea) : 0.0;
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

struct Look {
    std::string m_name;
    std::size_t m_outfit = 0;
    std::vector<std::string> m_clothing;
    std::map<std::string, std::array<double, 3>> m_colours;
    std::vector<std::vector<std::string>> m_hairStyles;
};

struct SkinTone {
    std::string m_name;
    double m_melanin = 0.0;
    double m_hemoglobin = 0.0;
};

/// The parts of a character's body every look shares.
struct BodyBuild {
    Character::RestBody m_body;
    Character::RigReduction m_reduction;
    Character::CharacterMesh m_bodyMesh;
    Character::Skeleton m_skeleton;
    Physics::Ragdoll m_ragdoll;
};

struct SharedBuild : BodyBuild {
    std::vector<Surface::SkinDecal> m_decals;
    std::vector<Gltf::CharacterAnimation> m_animations;
    std::vector<ClipRecord> m_clips;
    std::vector<std::string> m_warnings;
    std::vector<ShapeSlider> m_sliders;
    std::vector<ShapeBody> m_shapes;
};

std::vector<Look> looksOf(const Character::CharacterSpec& spec) {
    const std::vector<Character::OutfitSpec> noOutfits;
    const std::vector<Character::HairStyleSpec> noHairStyles;
    const std::vector<Character::OutfitSpec>& outfits = spec.m_creator ? spec.m_creator->m_outfits : noOutfits;
    const std::vector<Character::HairStyleSpec>& hairStyles =
        spec.m_creator ? spec.m_creator->m_hairStyles : noHairStyles;
    const auto wornBy = [](const Character::HairStyleSpec& style, const std::string& id) {
        return std::ranges::find(style.m_clothing, id) != style.m_clothing.end();
    };
    std::vector<std::string> everyStyle;
    if (!hairStyles.empty()) {
        for (const std::string& id : hairStyles.front().m_clothing) {
            if (std::ranges::all_of(hairStyles, [&](const auto& style) { return wornBy(style, id); })) {
                everyStyle.push_back(id);
            }
        }
    }
    std::vector<Look> looks;
    for (std::size_t outfit = 0; outfit < std::max<std::size_t>(outfits.size(), 1); ++outfit) {
        Look look{
            .m_name = spec.m_name,
            .m_outfit = outfit,
            .m_clothing = spec.m_clothing,
            .m_colours = {},
            .m_hairStyles = {}};
        if (!outfits.empty()) {
            look.m_name += "-" + outfits[outfit].m_name;
            look.m_clothing = outfits[outfit].m_clothing;
            look.m_colours = outfits[outfit].m_colours;
        }
        look.m_clothing.insert(look.m_clothing.end(), everyStyle.begin(), everyStyle.end());
        for (const Character::HairStyleSpec& style : hairStyles) {
            std::vector<std::string>& own = look.m_hairStyles.emplace_back();
            for (const std::string& id : style.m_clothing) {
                if (std::ranges::find(everyStyle, id) == everyStyle.end()) {
                    own.push_back(id);
                }
            }
        }
        looks.push_back(std::move(look));
    }
    return looks;
}

std::vector<SkinTone> skinTonesOf(const Character::CharacterSpec& spec) {
    if (!spec.m_creator || spec.m_creator->m_skinTints.empty()) {
        return {SkinTone{.m_name = {}, .m_melanin = spec.m_skin.m_melanin, .m_hemoglobin = spec.m_skin.m_hemoglobin}};
    }
    std::vector<SkinTone> tones;
    for (const Character::SkinTintSpec& tint : spec.m_creator->m_skinTints) {
        tones.push_back(
            SkinTone{.m_name = tint.m_name, .m_melanin = tint.m_melanin, .m_hemoglobin = tint.m_hemoglobin});
    }
    return tones;
}

ToolResult<std::vector<Surface::Garment>>
dressIn(const Look& look, const std::vector<std::string>& clothing, const Surface::Wardrobe* wardrobe) {
    using Result = ToolResult<std::vector<Surface::Garment>>;
    std::vector<Surface::Garment> garments;
    for (const std::string& id : clothing) {
        const Surface::Garment* garment = wardrobe == nullptr ? nullptr : wardrobe->find(id);
        if (garment == nullptr) {
            return Common::toolFailure<std::vector<Surface::Garment>>(
                ToolErrorCode::INVALID_ARGUMENT,
                wardrobe == nullptr ? "clothing " + id + " needs a wardrobe"
                                    : "clothing " + id + " is not in the wardrobe");
        }
        garments.push_back(*garment);
        const auto colour = look.m_colours.find(id);
        if (colour == look.m_colours.end()) {
            continue;
        }
        if (garment->m_texture) {
            return Common::toolFailure<std::vector<Surface::Garment>>(
                ToolErrorCode::INVALID_ARGUMENT,
                "creator colours " + id + " in " + look.m_name + ", but the garment is textured");
        }
        garments.back().m_colour = {
            static_cast<float>(colour->second[0]),
            static_cast<float>(colour->second[1]),
            static_cast<float>(colour->second[2]),
            1.0f};
    }
    return Result::success(std::move(garments));
}

struct LookGarments {
    std::vector<const Surface::Garment*> m_base;
    std::vector<std::vector<const Surface::Garment*>> m_hairStyles;

    [[nodiscard]] std::vector<const Surface::Garment*> worn() const {
        std::vector<const Surface::Garment*> all = m_base;
        for (const std::vector<const Surface::Garment*>& style : m_hairStyles) {
            all.insert(all.end(), style.begin(), style.end());
        }
        return all;
    }
};

ToolResult<Surface::SurfacedMesh> dressLook(
    const Character::AnnyModel& model,
    const Character::RestBody& body,
    const Character::CharacterMesh& bodyMesh,
    const LookGarments& garments) {
    using Result = ToolResult<Surface::SurfacedMesh>;
    ToolResult<Surface::SurfacedMesh> dressed = Surface::dressBody(model, body, bodyMesh, garments.m_base);
    if (!dressed) {
        return dressed;
    }
    Surface::SurfacedMesh look = std::move(dressed.value());
    const std::size_t baseVertices = look.m_mesh.m_vertices.size();
    const std::size_t baseCorners = look.m_mesh.m_indices.size();
    const auto baseSurfaces = static_cast<std::uint32_t>(garments.m_base.size());
    std::uint32_t firstSurface = baseSurfaces;
    for (const std::vector<const Surface::Garment*>& style : garments.m_hairStyles) {
        std::vector<const Surface::Garment*> worn = garments.m_base;
        worn.insert(worn.end(), style.begin(), style.end());
        ToolResult<Surface::SurfacedMesh> styled = Surface::dressBody(model, body, bodyMesh, worn);
        if (!styled) {
            return styled;
        }
        const Character::CharacterMesh& mesh = styled.value().m_mesh;
        if (mesh.m_indices.size() < baseCorners ||
            !std::equal(
                look.m_mesh.m_indices.begin(),
                look.m_mesh.m_indices.begin() + static_cast<std::ptrdiff_t>(baseCorners),
                mesh.m_indices.begin())) {
            return Common::toolFailure<Surface::SurfacedMesh>(
                ToolErrorCode::INVALID_ARGUMENT, "a hair style hides skin, so it cannot be swapped for another");
        }
        const auto shift = static_cast<std::uint32_t>(look.m_mesh.m_vertices.size() - baseVertices);
        for (std::size_t vertex = baseVertices; vertex < mesh.m_vertices.size(); ++vertex) {
            look.m_mesh.m_vertices.push_back(mesh.m_vertices[vertex]);
            look.m_vertexSurfaces.push_back(styled.value().m_vertexSurfaces[vertex] - baseSurfaces + firstSurface);
        }
        for (std::size_t corner = baseCorners; corner < mesh.m_indices.size(); ++corner) {
            look.m_mesh.m_indices.push_back(mesh.m_indices[corner] + shift);
        }
        firstSurface += static_cast<std::uint32_t>(style.size());
    }
    return Result::success(std::move(look));
}

ToolResult<void>
fitClips(const std::vector<Motion::MotionClip>& clips, const Character::Skeleton& skeleton, SharedBuild& shared) {
    for (const Motion::MotionClip& clip : clips) {
        ToolResult<Motion::FittedClip> fitted =
            Motion::fitClip(clip, skeleton, Motion::FitOptions{.m_loops = clip.m_loops});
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
            .m_terms = clip.m_provenance.m_terms,
            .m_frames = static_cast<std::uint32_t>(frames),
            .m_seconds = frames < 2 ? 0.0 : static_cast<double>(frames - 1) * clip.m_frameSeconds,
            .m_footDrift = slide.m_maximumDrift});
        if (slide.m_maximumDrift > FOOT_DRIFT_WARNING) {
            shared.m_warnings.push_back(
                "clip " + clip.m_name + " lets a pinned foot drift " +
                std::to_string(static_cast<int>(slide.m_maximumDrift * 1000.0)) +
                " mm, because the leg cannot reach where the foot landed");
        }
        shared.m_animations.push_back(Motion::reduceKeys(fitted.value(), skeleton));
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

ToolResult<BodyBuild> buildBody(const Character::CharacterSpec& spec, const Character::AnnyModel& model) {
    ToolResult<Character::RigReduction> reduction =
        Character::reduceRig(model.boneLabels(), model.boneParents(), spec.m_rig);
    if (!reduction) {
        return ToolResult<BodyBuild>::failure(reduction.error());
    }
    BodyBuild body;
    body.m_body = Character::toGltfFrame(Character::evaluateRestBody(model, spec.m_phenotype));
    body.m_reduction = std::move(reduction.value());
    body.m_bodyMesh = Character::buildBodyMesh(model, body.m_body, body.m_reduction);
    body.m_skeleton = Character::buildSkeleton(model, body.m_body, body.m_reduction);
    ToolResult<Physics::Ragdoll> ragdoll = Physics::fitRagdoll(
        body.m_skeleton, body.m_bodyMesh, spec.m_ragdoll.m_profile, Character::resolvedJointLimits(spec));
    if (!ragdoll) {
        return ToolResult<BodyBuild>::failure(ragdoll.error());
    }
    body.m_ragdoll = std::move(ragdoll.value());
    return ToolResult<BodyBuild>::success(std::move(body));
}

ToolResult<SharedBuild> buildShared(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory,
    const BuildOptions& options) {
    using Result = ToolResult<SharedBuild>;
    ToolResult<std::vector<Surface::SkinDecal>> decals = loadDecals(spec.m_skin, specDirectory);
    if (!decals) {
        return Result::failure(decals.error());
    }
    ToolResult<std::vector<Motion::MotionClip>> clips = loadClips(spec, model, specDirectory, options);
    if (!clips) {
        return Result::failure(clips.error());
    }
    SharedBuild shared;
    shared.m_decals = std::move(decals.value());
    for (const std::string& ignored : Character::ignoredPhenotypes(model, spec.m_phenotype)) {
        shared.m_warnings.push_back(
            "body.phenotype." + ignored + " was held at 0.5 because this Anny model does not let it be set");
    }
    ToolResult<BodyBuild> body = buildBody(spec, model);
    if (!body) {
        return Result::failure(body.error());
    }
    static_cast<BodyBuild&>(shared) = std::move(body.value());
    if (ToolResult<void> fitted = fitClips(clips.value(), shared.m_skeleton, shared); !fitted) {
        return Result::failure(fitted.error());
    }
    if (ToolResult<void> shapes = addShapeBodies(model, spec, shared.m_reduction, shared); !shapes) {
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
    std::span<const std::uint32_t> indices,
    Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh) {
    std::vector<Surface::SwaySurface> surfaces;
    for (std::size_t index = 0; index < worn.size(); ++index) {
        if (worn[index]->m_swayStiffness) {
            surfaces.push_back(Surface::SwaySurface{
                .m_surface = static_cast<std::uint32_t>(index) + 1,
                .m_name = worn[index]->m_id,
                .m_stiffness = *worn[index]->m_swayStiffness,
                .m_damping = worn[index]->m_swayDamping,
                .m_gravity = worn[index]->m_swayGravity,
                .m_drag = worn[index]->m_swayDrag,
                .m_guides = worn[index]->m_swayGuides.value_or(DEFAULT_GUIDES)});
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
    return Surface::addSwayChains(skeleton, mesh, vertexSurfaces, indices, surfaces);
}

nlohmann::json pointJson(const Common::Vec3d& point) {
    return nlohmann::json::array({point.x, point.y, point.z});
}

void addSpringChains(const Surface::SwayRig& sway, Gltf::CharacterAsset& asset) {
    for (const Surface::SwayChain& chain : sway.m_chains) {
        nlohmann::json settings{{"stiffness", chain.m_stiffness}, {"drag", chain.m_drag.value_or(SWAY_DRAG)}};
        if (chain.m_damping) {
            settings["damping"] = *chain.m_damping;
        }
        if (chain.m_gravity) {
            settings["gravityScale"] = *chain.m_gravity;
        }
        asset.m_boneExtras[chain.m_root][SPRING_CHAIN_KEY] = std::move(settings);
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
    const LookGarments& garments,
    const Surface::SurfacedMesh& dressed,
    const std::vector<std::uint32_t>& dressedVertices,
    const Character::CharacterMesh& mesh) {
    using Result = ToolResult<std::vector<Gltf::MorphTarget>>;
    std::vector<Gltf::MorphTarget> targets;
    for (const ShapeBody& shape : shared.m_shapes) {
        ToolResult<Surface::SurfacedMesh> reshaped = dressLook(model, shape.m_body, shape.m_bodyMesh, garments);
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
    const std::vector<Look>& looks,
    const Look& look,
    const std::vector<std::uint64_t>& hairStyleParts) {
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
    for (const Look& other : looks) {
        names.push_back(other.m_name);
    }
    nlohmann::json parts = nlohmann::json::array();
    for (const std::uint64_t mask : hairStyleParts) {
        parts.push_back(static_cast<std::int64_t>(mask));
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
        {"hairStyleParts", arrayOf("integer", std::move(parts))},
        {"skinTint", 0},
        {"outfit", look.m_outfit},
        {"hairStyle", 0}};
}

ToolResult<LookGarments> wearLook(
    const Character::CharacterSpec& spec,
    const Look& look,
    const Surface::Wardrobe* wardrobe,
    std::vector<std::vector<Surface::Garment>>& garments) {
    using Result = ToolResult<LookGarments>;
    garments.clear();
    garments.reserve(1 + look.m_hairStyles.size());
    ToolResult<std::vector<Surface::Garment>> base = dressIn(look, look.m_clothing, wardrobe);
    if (!base) {
        return Result::failure(base.error());
    }
    garments.push_back(std::move(base.value()));
    for (std::size_t style = 0; style < look.m_hairStyles.size(); ++style) {
        ToolResult<std::vector<Surface::Garment>> own = dressIn(look, look.m_hairStyles[style], wardrobe);
        if (!own) {
            return Result::failure(own.error());
        }
        for (const Surface::Garment& garment : own.value()) {
            if (!garment.m_cutout) {
                return Common::toolFailure<LookGarments>(
                    ToolErrorCode::INVALID_ARGUMENT,
                    "hair style " + spec.m_creator->m_hairStyles[style].m_name + " wears " + garment.m_id +
                        ", which is not cut out, so it cannot be hidden when another hair style is shown");
            }
        }
        garments.push_back(std::move(own.value()));
    }
    LookGarments worn;
    for (const Surface::Garment& garment : garments.front()) {
        worn.m_base.push_back(&garment);
    }
    for (std::size_t style = 1; style < garments.size(); ++style) {
        std::vector<const Surface::Garment*>& own = worn.m_hairStyles.emplace_back();
        for (const Surface::Garment& garment : garments[style]) {
            own.push_back(&garment);
        }
    }
    return Result::success(std::move(worn));
}

std::vector<std::uint64_t> hairStylePartsOf(
    const LookGarments& garments,
    const std::vector<Surface::SurfacePart>& parts) {
    std::vector<std::uint64_t> masks(garments.m_hairStyles.size(), 0);
    std::size_t firstSurface = garments.m_base.size() + 1;
    for (std::size_t style = 0; style < garments.m_hairStyles.size(); ++style) {
        const std::size_t endSurface = firstSurface + garments.m_hairStyles[style].size();
        for (std::size_t part = 0; part < parts.size(); ++part) {
            if (parts[part].m_surface >= firstSurface && parts[part].m_surface < endSurface) {
                masks[style] |= std::uint64_t{1} << (part + 1);
            }
        }
        firstSurface = endSurface;
    }
    return masks;
}

/// How the skin under the hair is tinted, for each vertex of the atlas.
struct ScalpTint {
    std::vector<float> m_shares;
    Surface::ScalpLook m_look;
};

/// What every hair style of the look covers, which is the scalp, so that whichever style is shown, the scalp between
/// its strand cards is the hair's colour and the uncovered skin keeps its own; none when the look grows no strand
/// cards.
std::optional<ScalpTint> scalpTint(
    const Character::CharacterSpec& spec,
    std::span<const Surface::Garment* const> worn,
    const Surface::SurfacedMesh& dressed,
    const Surface::AtlasedMesh& atlas,
    const Surface::BudgetedMesh& budgeted,
    const Surface::SplitMesh& split) {
    if (!spec.m_shading.m_hairStrands) {
        return std::nullopt;
    }
    std::optional<std::vector<float>> covered;
    std::array<float, 3> darkest{1.0f, 1.0f, 1.0f};
    for (std::size_t index = 0; index < worn.size(); ++index) {
        if (!worn[index]->m_strandLength || !worn[index]->m_texture) {
            continue;
        }
        std::vector<bool> covering(worn.size() + 1, false);
        covering[index + 1] = true;
        const std::vector<float> shares = Surface::coveredShares(dressed, covering, SCALP_REACH, SCALP_SOFTENING);
        if (!covered) {
            covered = shares;
        } else {
            for (std::size_t vertex = 0; vertex < shares.size(); ++vertex) {
                (*covered)[vertex] = std::min((*covered)[vertex], shares[vertex]);
            }
        }
        const std::array<float, 3> colour = meanColour(*worn[index]);
        if (colour[0] + colour[1] + colour[2] < darkest[0] + darkest[1] + darkest[2]) {
            darkest = colour;
        }
    }
    if (!covered) {
        return std::nullopt;
    }
    ScalpTint tint{.m_shares = {}, .m_look = Surface::ScalpLook{}};
    tint.m_look.m_colour = {darkest[0] * SCALP_SHARE, darkest[1] * SCALP_SHARE, darkest[2] * SCALP_SHARE};
    tint.m_shares.reserve(atlas.m_sourceVertices.size());
    for (std::size_t vertex = 0; vertex < atlas.m_sourceVertices.size(); ++vertex) {
        const std::uint32_t dressedVertex =
            budgeted.m_sourceVertices[split.m_restSourceVertices[atlas.m_sourceVertices[vertex]]];
        tint.m_shares.push_back((*covered)[dressedVertex]);
    }
    return tint;
}

ToolResult<BuiltCharacter> buildLook(
    const Character::CharacterSpec& spec,
    const std::vector<Look>& looks,
    const Look& look,
    const BuildResources& resources,
    const SharedBuild& shared) {
    using Result = ToolResult<BuiltCharacter>;
    const Character::AnnyModel& model = *resources.m_model;
    std::vector<std::vector<Surface::Garment>> garments;
    ToolResult<LookGarments> lookGarments = wearLook(spec, look, resources.m_wardrobe, garments);
    if (!lookGarments) {
        return Result::failure(lookGarments.error());
    }
    const std::vector<const Surface::Garment*> worn = lookGarments.value().worn();

    BuiltCharacter built;
    BuildReport& report = built.m_report;
    report.m_name = look.m_name;
    report.m_warnings = shared.m_warnings;
    report.m_clips = shared.m_clips;

    ToolResult<Surface::SurfacedMesh> dressed =
        dressLook(model, shared.m_body, shared.m_bodyMesh, lookGarments.value());
    if (!dressed) {
        return Result::failure(dressed.error());
    }
    std::vector<bool> covering{false};
    for (const Surface::Garment* garment : worn) {
        covering.push_back(!garment->m_cutout);
    }
    Surface::hideCoveredSurfaces(dressed.value(), covering);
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
    const bool clothApart = spec.m_shading.m_skinScattering > 0.0 || spec.m_shading.m_clothWeave;
    const auto growsCards = [&](const Surface::SurfacePart& part) {
        const Surface::Garment& garment = *worn[part.m_surface - 1];
        return spec.m_shading.m_hairStrands && garment.m_strandLength.has_value() && garment.m_texture.has_value();
    };
    const auto cardGarments = static_cast<std::size_t>(std::ranges::count_if(split.m_parts, growsCards));
    const std::size_t parts = split.m_parts.size() + 2 * cardGarments + (clothApart ? 1 : 0);
    if (parts >= MAX_HIDDEN_PARTS) {
        return Common::toolFailure<BuiltCharacter>(
            ToolErrorCode::INVALID_ARGUMENT,
            look.m_name + " has " + std::to_string(parts) + " parts, more than the " +
                std::to_string(MAX_HIDDEN_PARTS - 1) + " a mesh can hide");
    }
    const std::vector<float> densities = atlasDensities(split.m_rest, shared.m_skeleton, worn);
    ToolResult<Surface::AtlasedMesh> atlas =
        Surface::packAtlas(split.m_rest, densities, spec.m_textureSize, ATLAS_PADDING);
    if (!atlas) {
        return Result::failure(atlas.error());
    }
    std::vector<std::unique_ptr<Surface::GarmentShader>> garmentShaders;
    for (const Surface::Garment* garment : worn) {
        garmentShaders.push_back(std::make_unique<Surface::GarmentShader>(*garment));
        report.m_garments.push_back(GarmentRecord{
            .m_id = garment->m_id,
            .m_name = garment->m_name,
            .m_author = garment->m_author,
            .m_licence = garment->m_licence});
    }
    const std::vector<std::optional<std::array<float, 3>>> eyes =
        Surface::eyeDirections(atlas.value(), 0, *resources.m_skinRegions);
    const std::optional<ScalpTint> scalp = scalpTint(spec, worn, dressed.value(), atlas.value(), budgeted, split);
    const std::vector<SkinTone> tones = skinTonesOf(spec);
    std::vector<Surface::AtlasMaps> toneMaps;
    for (const SkinTone& tone : tones) {
        const Surface::SkinLayers layers{
            .m_melanin = tone.m_melanin,
            .m_hemoglobin = tone.m_hemoglobin,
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
        std::vector<const Surface::SurfaceShader*> shaders{skin.value().get()};
        for (const std::unique_ptr<Surface::GarmentShader>& shader : garmentShaders) {
            shaders.push_back(shader.get());
        }
        toneMaps.push_back(Surface::bakeAtlas(atlas.value(), shaders, ATLAS_PADDING));
        Surface::paintEyes(atlas.value(), eyes, Surface::EyeLook{}, toneMaps.back());
        if (scalp) {
            Surface::paintScalp(atlas.value(), scalp->m_shares, scalp->m_look, toneMaps.back());
        }
    }

    std::optional<Surface::RgbaImage> skinMap;
    if (spec.m_shading.m_skinScattering > 0.0) {
        std::vector<bool> skin;
        skin.reserve(atlas.value().m_vertexSurfaces.size());
        for (std::size_t vertex = 0; vertex < eyes.size(); ++vertex) {
            skin.push_back(atlas.value().m_vertexSurfaces[vertex] == 0 && !eyes[vertex].has_value());
        }
        const std::vector<std::array<float, 2>> values =
            Surface::skinScatteringValues(atlas.value().m_mesh, skin, SCATTERING_SCALES);
        skinMap = Surface::bakeVertexValues(
            atlas.value(), values, spec.m_textureSize / SKIN_MAP_SHRINK, {0.0f, 1.0f}, ATLAS_PADDING / SKIN_MAP_SHRINK);
    }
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
    std::vector<Surface::SurfacePart> cardParts;
    std::vector<bool> underCards;
    std::vector<std::uint32_t> swayIndices;
    for (std::size_t part = 0; part < split.m_parts.size(); ++part) {
        const Surface::Garment& garment = *worn[split.m_parts[part].m_surface - 1];
        if (garment.m_swayStiffness) {
            swayIndices.insert(swayIndices.end(), partIndices[part].begin(), partIndices[part].end());
        }
        if (!growsCards(split.m_parts[part])) {
            continue;
        }
        const double length = *garment.m_strandLength;
        const std::uint32_t seed = nameSeed(garment.m_id);
        const Surface::HairCardLayout under{
            .m_cardsPerSquareMetre = UNDER_CARDS_PER_SQUARE_METRE,
            .m_length = UNDER_CARD_LENGTH_SHARE * length,
            .m_rootWidth = UNDER_CARD_ROOT_WIDTH,
            .m_tipWidth = UNDER_CARD_TIP_WIDTH,
            .m_segments = UNDER_CARD_SEGMENTS,
            .m_lift = UNDER_CARD_LIFT,
            .m_seed = seed};
        const Surface::HairCardLayout outer{
            .m_cardsPerSquareMetre = OUTER_CARDS_PER_SQUARE_METRE,
            .m_length = length,
            .m_rootWidth = OUTER_CARD_ROOT_WIDTH,
            .m_tipWidth = OUTER_CARD_TIP_WIDTH,
            .m_segments = OUTER_CARD_SEGMENTS,
            .m_lift = OUTER_CARD_LIFT,
            .m_strays = garment.m_messiness.value_or(0.0f),
            .m_seed = seed + 1};
        for (const Surface::HairCardLayout* layout : {&under, &outer}) {
            const Surface::HairCards cards =
                Surface::growHairCards(mesh, partIndices[part], *garment.m_texture, *layout);
            const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
            for (std::size_t vertex = 0; vertex < cards.m_mesh.m_vertices.size(); ++vertex) {
                mesh.m_vertices.push_back(cards.m_mesh.m_vertices[vertex]);
                dressedVertices.push_back(dressedVertices[cards.m_sourceVertices[vertex]]);
            }
            Surface::SurfacePart& cardPart = cardParts.emplace_back();
            cardPart.m_surface = split.m_parts[part].m_surface;
            for (const std::uint32_t index : cards.m_mesh.m_indices) {
                cardPart.m_indices.push_back(first + index);
            }
            underCards.push_back(layout == &under);
        }
    }
    Character::Skeleton skeleton = shared.m_skeleton;
    const Surface::SwayRig sway = swayHair(worn, dressed.value(), dressedVertices, swayIndices, skeleton, mesh);
    ToolResult<std::vector<Gltf::MorphTarget>> targets =
        morphTargets(model, shared, skeleton, lookGarments.value(), dressed.value(), dressedVertices, mesh);
    if (!targets) {
        return Result::failure(targets.error());
    }

    Gltf::CharacterAsset& asset = built.m_asset;
    asset.m_name = look.m_name;
    asset.m_skeleton = std::move(skeleton);
    asset.m_animations = shared.m_animations;
    addSpringChains(sway, asset);
    for (const Physics::RagdollBody& ragdollBody : shared.m_ragdoll.m_bodies) {
        asset.m_boneExtras[ragdollBody.m_bone][Physics::COMPONENTS_EXTRA] =
            Physics::ragdollComponents(shared.m_ragdoll, ragdollBody);
    }
    std::vector<std::uint32_t> clothIndices;
    if (clothApart) {
        std::vector<std::uint32_t> skinIndices;
        for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += 3) {
            std::vector<std::uint32_t>& into =
                atlas.value().m_vertexSurfaces[mesh.m_indices[corner]] == 0 ? skinIndices : clothIndices;
            into.insert(
                into.end(),
                mesh.m_indices.begin() + static_cast<std::ptrdiff_t>(corner),
                mesh.m_indices.begin() + static_cast<std::ptrdiff_t>(corner + 3));
        }
        mesh.m_indices = std::move(skinIndices);
    }
    const double clothMetresPerUnit = metresPerTextureUnit(mesh, clothIndices);
    asset.m_mesh = std::move(mesh);
    asset.m_morphTargets = std::move(targets.value());
    if (!shared.m_sliders.empty()) {
        addBoneShapes(shared, asset);
        asset.m_rootExtras[Physics::COMPONENTS_EXTRA][SHAPE_COMPONENT] = shapeComponent(shared);
    }
    std::vector<Surface::SurfacePart> drawnParts = split.m_parts;
    drawnParts.insert(drawnParts.end(), cardParts.begin(), cardParts.end());
    if (spec.m_creator) {
        asset.m_rootExtras[Physics::COMPONENTS_EXTRA][CREATOR_KIT_COMPONENT] =
            creatorKitComponent(spec, looks, look, hairStylePartsOf(lookGarments.value(), drawnParts));
    }
    ToolResult<Gltf::PngImage> baseColour = png(look.m_name + "_baseColor", toneMaps.front().m_baseColour);
    ToolResult<Gltf::PngImage> normal = png(look.m_name + "_normal", toneMaps.front().m_normal);
    ToolResult<Gltf::PngImage> occlusionRoughness =
        png(look.m_name + "_occlusionRoughness", toneMaps.front().m_occlusionRoughness);
    for (ToolResult<Gltf::PngImage>* image : {&baseColour, &normal, &occlusionRoughness}) {
        if (!*image) {
            return Result::failure(image->error());
        }
        asset.m_images.push_back(std::move(image->value()));
    }
    asset.m_material.m_name = look.m_name + "_material";
    asset.m_material.m_baseColorImage = 0;
    asset.m_material.m_normalImage = 1;
    asset.m_material.m_metallicRoughnessImage = 2;
    asset.m_material.m_occlusionImage = 2;
    Gltf::CharacterMaterial clothing = asset.m_material;
    clothing.m_name = look.m_name + "_clothing_material";
    if (skinMap) {
        ToolResult<Gltf::PngImage> image = png(look.m_name + "_skin", *skinMap);
        if (!image) {
            return Result::failure(image.error());
        }
        asset.m_material.m_skin = Gltf::SkinShading{
            .m_image = static_cast<std::uint32_t>(asset.m_images.size()),
            .m_scattering = static_cast<float>(spec.m_shading.m_skinScattering),
            .m_curvature = SKIN_CURVATURE};
        asset.m_images.push_back(std::move(image.value()));
    }
    for (std::size_t part = 0; part < split.m_parts.size(); ++part) {
        const Surface::Garment& garment = *worn[split.m_parts[part].m_surface - 1];
        const std::string name = look.m_name + "_" + garment.m_id;
        ToolResult<Gltf::CharacterMaterial> material = cutoutMaterial(name, garment, asset.m_images);
        if (!material) {
            return Result::failure(material.error());
        }
        if (growsCards(split.m_parts[part])) {
            for (std::size_t channel = 0; channel < COLOUR_CHANNELS; ++channel) {
                material.value().m_baseColorFactor[channel] = UNDERCOAT_SHARE;
            }
            material.value().m_roughnessFactor = UNDERCOAT_ROUGHNESS;
        }
        asset.m_parts.push_back(
            Gltf::CharacterPart{.m_indices = std::move(partIndices[part]), .m_material = std::move(material.value())});
    }
    std::optional<std::array<std::uint32_t, 2>> cardTiles;
    for (std::size_t card = 0; card < cardParts.size(); ++card) {
        if (!cardTiles) {
            const Surface::StrandTiles tiles = Surface::strandCardTiles(
                CARD_TILE_LENGTH, CARD_TILE_WIDTH, Surface::HairCardLayout{}.m_bands, CARD_TILE_STRANDS, 1);
            ToolResult<Gltf::PngImage> colour = png(look.m_name + "_strands", tiles.m_colour);
            ToolResult<Gltf::PngImage> shift = png(look.m_name + "_strandShift", tiles.m_shift);
            for (ToolResult<Gltf::PngImage>* image : {&colour, &shift}) {
                if (!*image) {
                    return Result::failure(image->error());
                }
            }
            const auto first = static_cast<std::uint32_t>(asset.m_images.size());
            cardTiles = std::array<std::uint32_t, 2>{first, first + 1};
            asset.m_images.push_back(std::move(colour.value()));
            asset.m_images.push_back(std::move(shift.value()));
        }
        const Surface::Garment& garment = *worn[cardParts[card].m_surface - 1];
        const float share = underCards[card] ? UNDER_CARD_SHARE : 1.0f;
        const std::array<float, 3> mean = meanColour(garment);
        const std::array<float, 3> colour{mean[0] * share, mean[1] * share, mean[2] * share};
        Gltf::CharacterMaterial material;
        material.m_name =
            look.m_name + "_" + garment.m_id + (underCards[card] ? "_underStrands_material" : "_strands_material");
        material.m_baseColorFactor = {colour[0], colour[1], colour[2], 1.0f};
        material.m_roughnessFactor = garment.m_roughness;
        material.m_baseColorImage = (*cardTiles)[0];
        material.m_cutout = true;
        material.m_strand = Gltf::StrandShading{
            .m_flowImage = std::nullopt,
            .m_shiftImage = (*cardTiles)[1],
            .m_shiftScale = CARD_SHIFT_SCALE,
            .m_specular = underCards[card] ? UNDER_CARD_SPECULAR : CARD_SPECULAR,
            .m_primaryColour = {CARD_PRIMARY_SHARE, CARD_PRIMARY_SHARE, CARD_PRIMARY_SHARE},
            .m_secondaryColour = colour};
        asset.m_parts.push_back(
            Gltf::CharacterPart{.m_indices = std::move(cardParts[card].m_indices), .m_material = std::move(material)});
    }
    if (!clothIndices.empty()) {
        if (spec.m_shading.m_clothWeave) {
            ToolResult<Gltf::PngImage> weave =
                png(look.m_name + "_weave", Surface::weaveNormalTile(WEAVE_SIZE, WEAVE_THREADS, WEAVE_DEPTH));
            if (!weave) {
                return Result::failure(weave.error());
            }
            clothing.m_detailNormal = Gltf::DetailNormal{
                .m_image = static_cast<std::uint32_t>(asset.m_images.size()),
                .m_tiling = static_cast<float>(clothMetresPerUnit / WEAVE_TILE_METRES),
                .m_strength = WEAVE_STRENGTH,
                .m_fadeStart = WEAVE_FADE_START_METRES,
                .m_fadeEnd = WEAVE_FADE_END_METRES};
            asset.m_images.push_back(std::move(weave.value()));
            clothing.m_sheen = Gltf::Sheen{
                .m_colour = {SHEEN_SHARE, SHEEN_SHARE, SHEEN_SHARE},
                .m_colourImage = 0,
                .m_roughness = SHEEN_ROUGHNESS};
        }
        asset.m_parts.push_back(
            Gltf::CharacterPart{.m_indices = std::move(clothIndices), .m_material = std::move(clothing)});
    }
    for (std::size_t tone = 0; tone < tones.size() && !tones[tone].m_name.empty(); ++tone) {
        Gltf::MaterialVariant variant{.m_name = tones[tone].m_name, .m_material = asset.m_material};
        variant.m_material.m_name = look.m_name + "_" + tones[tone].m_name + "_material";
        if (tone > 0) {
            ToolResult<Gltf::PngImage> image =
                png(look.m_name + "_" + tones[tone].m_name + "_baseColor", toneMaps[tone].m_baseColour);
            if (!image) {
                return Result::failure(image.error());
            }
            variant.m_material.m_baseColorImage = static_cast<std::uint32_t>(asset.m_images.size());
            asset.m_images.push_back(std::move(image.value()));
        }
        asset.m_materialVariants.push_back(std::move(variant));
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

ToolResult<FittedBody> fitBody(const Character::CharacterSpec& spec, const Character::AnnyModel& model) {
    ToolResult<BodyBuild> body = buildBody(spec, model);
    if (!body) {
        return ToolResult<FittedBody>::failure(body.error());
    }
    return ToolResult<FittedBody>::success(
        FittedBody{std::move(body.value().m_skeleton), std::move(body.value().m_ragdoll)});
}

ToolResult<Motion::MotionClip> loadClip(const std::filesystem::path& path, const Character::AnnyModel& model) {
    ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return ToolResult<Motion::MotionClip>::failure(text.error());
    }
    if (!path.string().ends_with(Motion::KEYED_CLIP_EXTENSION)) {
        return Motion::parseClipJson(text.value());
    }
    ToolResult<Motion::KeyedClip> keyed = Motion::parseKeyedClipJson(text.value());
    if (!keyed) {
        return ToolResult<Motion::MotionClip>::failure(keyed.error());
    }
    ToolResult<Motion::ClipSkeleton> canonical = Motion::canonicalSkeleton(model);
    if (!canonical) {
        return ToolResult<Motion::MotionClip>::failure(canonical.error());
    }
    return Motion::sampleKeyedClip(keyed.value(), canonical.value());
}

ToolResult<std::vector<BuiltCharacter>> buildCharacters(
    const Character::CharacterSpec& spec,
    const BuildResources& resources,
    const std::filesystem::path& specDirectory,
    const BuildOptions& options) {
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
    ToolResult<SharedBuild> shared = buildShared(spec, model, specDirectory, options);
    if (!shared) {
        return Result::failure(shared.error());
    }
    std::vector<BuiltCharacter> characters;
    const std::vector<Look> looks = looksOf(spec);
    for (const Look& look : looks) {
        ToolResult<BuiltCharacter> built = buildLook(spec, looks, look, resources, shared.value());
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
    const std::filesystem::path& specDirectory,
    const BuildOptions& options) {
    ToolResult<std::vector<BuiltCharacter>> characters = buildCharacters(spec, resources, specDirectory, options);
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
