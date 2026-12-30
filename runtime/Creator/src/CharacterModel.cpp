#include "MakersDozen/Creator/CharacterModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <utility>

#include "AccessoryMesh.h"
#include "Canvas.h"
#include "Easing.h"
#include "EyeMesh.h"
#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Mat4.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/StandardMaterial.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Sampler.h"
#include "Junk/Shaders/ClothCanvas.h"
#include "Junk/Shaders/ClothPrint.h"
#include "Junk/Shaders/CreatorGuideVariants.h"
#include "Junk/Shaders/CreatorItemVariants.h"
#include "Junk/Shaders/CreatorStudioVariants.h"
#include "Junk/Shaders/HumanAccessoryLeanVariants.h"
#include "Junk/Shaders/HumanAccessoryVariants.h"
#include "Junk/Shaders/HumanClothLeanVariants.h"
#include "Junk/Shaders/HumanClothVariants.h"
#include "Junk/Shaders/HumanEyeVariants.h"
#include "Junk/Shaders/HumanHairCasterVariants.h"
#include "Junk/Shaders/HumanHairVariants.h"
#include "Junk/Shaders/HumanHeadLeanVariants.h"
#include "Junk/Shaders/HumanHeadVariants.h"
#include "Junk/Shaders/HumanSkinLeanVariants.h"
#include "Junk/Shaders/HumanSkinVariants.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/ClothPaint.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/Creases.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/FabricWeave.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/HairCover.h"
#include "MakersDozen/Creator/HairMotion.h"
#include "MakersDozen/Creator/HairPress.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/Hems.h"
#include "MakersDozen/Creator/MuscleMotion.h"
#include "MakersDozen/Creator/Outfit.h"
#include "MakersDozen/Creator/OutfitCover.h"
#include "MakersDozen/Creator/PushedSleeve.h"
#include "MakersDozen/Creator/ScalpDistance.h"
#include "MakersDozen/Creator/ShortHair.h"
#include "MakersDozen/Creator/ShoulderMap.h"
#include "MakersDozen/Creator/SkinCharts.h"
#include "MakersDozen/Creator/SkinMark.h"
#include "MakersDozen/Creator/SkinPaint.h"
#include "MakersDozen/Creator/SoftMotion.h"
#include "MakersDozen/Creator/StrandOrder.h"
#include "MakersDozen/Creator/SurfaceLooks.h"
#include "MakersDozen/Creator/SurfaceRings.h"
#include "MakersDozen/Creator/TuckRoom.h"
#include "MakersDozen/Creator/VeinNetwork.h"
#include "MakersDozen/Creator/WornAccessory.h"
#include "MarkBrushes.h"
#include "Noise.h"
#include "SkinSheets.h"
#include "StrandSheet.h"
#include "SurfaceMaps.h"

namespace MakersDozen::Creator {

namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Mat4;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr std::string_view SKIN_FILE = "skins.mdca";
/// The skin laid out flat, for the marks on it.
constexpr std::string_view CHART_FILE = "charts.mdca";
constexpr std::string_view HAIR_DIRECTORY = "hair/";
constexpr std::string_view ACCESSORY_DIRECTORY = "accessories/";
constexpr std::string_view HEAD_FILE = "hair/head.mdca";
constexpr std::string_view VEIN_FILE = "veins.mdca";
constexpr std::string_view CREASE_FILE = "creases.mdca";
/// How many numbers `renderMuscleFollows` and `renderMuscleWays` have for a vertex, and what the vertex holds for 0 of
/// the latter.
constexpr std::size_t FOLLOWS = 4;
constexpr std::size_t WAYS = 2;
constexpr int WAY_MIDDLE = 128;
constexpr float TEMPLATE_HEIGHT = 1.62f;
constexpr float TEMPLATE_EYE_RADIUS = 0.0128f;
constexpr float JOINT_REACH = 0.6f;
constexpr float CASTER_SHARE = 0.45f;
constexpr float CASTER_WIDTH = 0.0075f;
/// How much light the lips keep from the teeth where they meet, and how far open a mouth is where they keep none.
constexpr float MOUTH_DARKNESS = 0.97f;
constexpr float MOUTH_LIT = 0.35f;
constexpr float SKULL_HOLD = 0.45f;
constexpr float HAIR_GAP = 0.004f;
/// How far below the middle of the head the skin that hair lies on ends, in metres.
constexpr float HEAD_BELOW = 0.10f;
/// The hairs a strand of the head's hair stands for from afar.
constexpr float HAIR_BUNDLE = 1.9f;
/// How many hairs a strand of the head's hair shows from close up, and how much wider than one hair it is.
constexpr float HAIRS_IN_STRAND = 5.0f;
constexpr float STRAND_WIDTH = 1.8f;
/// The same for the body's hair, which is too fine to see from afar.
constexpr float BODY_HAIR_BUNDLE = 0.45f;
/// Fewest strands drawn from afar, as a share, and how many more are drawn than would just cover the hair.
constexpr float FEWEST_STRANDS = 0.25f;
constexpr float SPARE_STRANDS = 1.3f;
/// How much wider strands are the fewer there are, as a power: at 1, they would cover as much together.
constexpr float WIDER = 0.75f;
/// How many pixels a metre covers in the picture where a character is close enough for its finest meshes.
constexpr float FINE_FROM = 800.0f;
/// How many pixels a strand of hair may be off its curve.
constexpr float STRAY_PIXELS = 2.4f;
/// How much of the front of a character is seen at most, in square metres and as a share of the picture.
constexpr float COVERED_SQUARE_METRES = 0.6f;
constexpr float COVERED_SHARE = 0.6f;
/// About how many instructions shaders run for a triangle of skin or cloth, one of hair, a pixel the character covers
/// and any pixel, in millions.
constexpr float SURFACE_WORK = 0.0005f;
constexpr float RIBBON_WORK = 0.0020f;
constexpr float COVERED_WORK = 0.0018f;
constexpr float PIXEL_WORK = 0.0006f;
/// By how much the size in the picture changes before the levels of detail are chosen again.
constexpr float DETAIL_STEP = 1.05f;
/// The share of its points hair keeps on a device that draws fewer strands, and the share of strands from which on it
/// keeps all.
constexpr float FEWER_POINTS = 0.65f;
constexpr float ALL_POINTS_FROM = 0.75f;
/// How far skin under clothes is drawn in, in metres, and over how many triangles from their edges that sets in.
constexpr float TUCK = 0.006f;
constexpr int TUCK_RINGS = 3;
constexpr std::uint32_t SWAY_ROWS = 3;
constexpr std::uint32_t MUSCLE_ROWS = 2;
constexpr std::size_t THIGHS = SoftMotion::THIGHS;
/// A limb takes two texels of the last row: either end and its radius. The limbs at rest follow.
constexpr std::size_t LIMB_TEXELS = 2;
/// How far cloth stays off the thighs, in metres.
constexpr float THIGH_CLEARANCE = 0.008f;
/// How far down a thigh cloth reaches at most to be taken along by it.
constexpr float SHORT_OF_THE_KNEE = 0.55f;
constexpr std::string_view SHAPE_ENDING = ".mdca";
constexpr std::string_view NORMAL_ENDING = "_normal.jpg";
constexpr std::string_view DIFFUSE_ENDING = "_diffuse.jpg";
constexpr std::string_view SHADE_ENDING = "_shade.jpg";
constexpr std::string_view ZONES_ENDING = "_zones.jpg";
constexpr std::string_view PANELS_ENDING = "_panels.png";
/// The files of a garment that is painted after a design, and of one that has its own picture.
constexpr std::array DESIGNED_ENDINGS{SHAPE_ENDING, NORMAL_ENDING, SHADE_ENDING, ZONES_ENDING, PANELS_ENDING};
constexpr std::array FINISHED_ENDINGS{SHAPE_ENDING, NORMAL_ENDING, DIFFUSE_ENDING};
constexpr std::array
    GARMENT_ENDINGS{SHAPE_ENDING, NORMAL_ENDING, DIFFUSE_ENDING, SHADE_ENDING, ZONES_ENDING, PANELS_ENDING};
constexpr std::string_view PICTURE_DIRECTORY = "pictures/";
/// The pictures inside of the file of a garment that a game brought.
constexpr std::string_view OWN_COLOURS = "colours";
constexpr std::string_view OWN_NORMALS = "normals";
constexpr std::string_view OWN_FINISH = "finish";
/// How far under the hems of trousers a shoe starts to count as lying under them, in metres. No less than what the
/// shaders put behind it, or parts of the shoe would trade places.
constexpr float COVER_REACH = 0.04f;
/// How far in front of its place what lies on clothes is drawn, for them not to hide it where they swing outwards.
constexpr float ON_CLOTHES = -0.35f;
/// How far above what is worn on a wrist a sleeve ends, in metres.
constexpr float ABOVE_WRISTBAND = 0.006f;
/// How far clothes keep from the skin at least, in metres.
constexpr float LEAST_OFF_SKIN = 0.0022f;
/// How far from the skin a garment that others are tucked into keeps at least, in metres.
constexpr float TUCKING_ROOM = 0.005f;
/// How loose a top hangs at most where outerwear holds it together.
constexpr float LOOSEST_TOP_INSIDE = -0.7f;
/// The share of its thickness a top keeps where an arm leans on it.
constexpr float TOP_FIRMNESS = 0.45f;
/// As large as the maps of the veins, which are read texel by texel.
/// Lets a picture keep its size.
constexpr std::uint32_t ANY_HEIGHT = std::numeric_limits<std::uint32_t>::max();
/// How much darker hair is where it leaves the skin.
constexpr float ROOT_SHADE = 0.7f;
constexpr float SCALP_ROOT_WIDTH = 0.75f;

std::span<const std::string_view> endingsOf(const OutfitPiece& piece) {
    return piece.isOwn()        ? std::span<const std::string_view>(&SHAPE_ENDING, 1)
           : piece.m_isDesigned ? std::span<const std::string_view>(DESIGNED_ENDINGS)
                                : std::span<const std::string_view>(FINISHED_ENDINGS);
}

using Slot = ClothSlot;

constexpr std::size_t PLACES = SoftMotion::GARMENTS;
constexpr std::size_t NO_SKIN = TuckRoom::NO_SKIN;

struct SkinVertex {
    Vec3 m_position{};
    std::array<std::int16_t, 4> m_normal{};
    std::array<std::int16_t, 4> m_tangent{};
    std::array<std::uint16_t, 2> m_uv{};
    JointInfluences m_influences{};
    /// Occlusion, thinness and curvature.
    std::array<std::uint8_t, 4> m_complexion{};
    /// The muscle under the skin, how far behind its place clothes put it, 0 for bare skin, and the `renderMuscleWays`
    /// of `body.mdca`, from `WAY_MIDDLE` on.
    std::array<std::uint8_t, 4> m_muscle{};
    /// As `renderMuscleFollows` of `body.mdca`.
    std::array<std::int16_t, 4> m_follow{};
};
static_assert(sizeof(SkinVertex) == 64);

Render::MeshVertexLayout skinLayout() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(SkinVertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, 0},
            {Input::NORMAL, Format::SNORM16X4, 12},
            {Input::TANGENT, Format::SNORM16X4, 20},
            {Input::TEXCOORD0, Format::UNORM16X2, 28},
            {Input::CUSTOM3, Format::UINT16X4, offsetof(SkinVertex, m_influences.m_joints)},
            {Input::CUSTOM4, Format::UINT16X4, offsetof(SkinVertex, m_influences.m_weights)},
            {Input::CUSTOM0, Format::UNORM8X4, offsetof(SkinVertex, m_complexion)},
            {Input::CUSTOM1, Format::UINT8X4, offsetof(SkinVertex, m_muscle)},
            {Input::CUSTOM2, Format::SNORM16X4, offsetof(SkinVertex, m_follow)}}};
}

struct ClothVertex {
    Vec3 m_position{};
    std::array<std::int16_t, 4> m_normal{};
    std::array<std::int16_t, 4> m_tangent{};
    std::array<std::uint16_t, 2> m_uv{};
    JointInfluences m_influences{};
    SkinUnder m_skin{};
    std::array<std::uint16_t, 4> m_nodes{};
    std::array<std::uint8_t, 4> m_nodeWeights{};
    /// How far the cloth may come closer to what it lies on, over `ClothLayers::NEAR`, how deep it lies under other
    /// clothes, whether it is a sleeve's, and whether outerwear holds it.
    std::array<std::uint8_t, 4> m_fit{};
};
static_assert(sizeof(ClothVertex) == 84);

Render::MeshVertexLayout clothLayout() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(ClothVertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, 0},
            {Input::NORMAL, Format::SNORM16X4, 12},
            {Input::TANGENT, Format::SNORM16X4, 20},
            {Input::TEXCOORD0, Format::UNORM16X2, 28},
            {Input::CUSTOM6, Format::UINT16X4, offsetof(ClothVertex, m_influences.m_joints)},
            {Input::CUSTOM7, Format::UINT16X4, offsetof(ClothVertex, m_influences.m_weights)},
            {Input::CUSTOM0, Format::UINT16X4, offsetof(ClothVertex, m_skin.m_influences.m_joints)},
            {Input::CUSTOM1, Format::UINT16X4, offsetof(ClothVertex, m_skin.m_influences.m_weights)},
            {Input::CUSTOM2, Format::SNORM8X4, offsetof(ClothVertex, m_skin.m_away)},
            {Input::CUSTOM3, Format::UINT16X4, offsetof(ClothVertex, m_nodes)},
            {Input::CUSTOM4, Format::UNORM8X4, offsetof(ClothVertex, m_nodeWeights)},
            {Input::CUSTOM5, Format::UNORM8X4, offsetof(ClothVertex, m_fit)}}};
}

/// A corner of the ribbons a hair mesh repeats: the point along the strand, the ribbon's edge, -1 or 1, and which
/// strand of the repeat.
using RibbonCorner = Vec3;

Render::MeshVertexLayout ribbonLayout() {
    return {
        .m_stride = sizeof(RibbonCorner),
        .m_attributes = {{Render::MaterialVertexInput::POSITION, Rhi::VertexFormat::FLOAT32X3, 0}}};
}

/// How the width of strands changes along them, as shares of the greatest.
struct StrandTaper {
    float m_root = 0.85f;
    float m_tip = 0.35f;
};

Render::MeshVertexLayout eyeLayout() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(EyeVertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, 0},
            {Input::NORMAL, Format::FLOAT32X3, 12},
            {Input::CUSTOM0, Format::FLOAT32X4, 24},
            {Input::JOINTS0, Format::UINT8X4, 40},
            {Input::WEIGHTS0, Format::UNORM8X4, 44}}};
}

std::uint8_t share(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

std::int16_t signedShare(float value) {
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
}

std::array<std::int16_t, 4> packed(const Vec3& direction, float w) {
    return {signedShare(direction.x), signedShare(direction.y), signedShare(direction.z), signedShare(w)};
}

/// Whether two recipes give the same body under the same clothes.
bool sameBody(const CharacterRecipe& a, const CharacterRecipe& b) {
    using R = CharacterRecipe;
    constexpr std::array<float R::*, 21> SHAPES{&R::m_gender,      &R::m_ageYears,   &R::m_heightCentimetres,
                                                &R::m_muscle,      &R::m_weight,     &R::m_proportions,
                                                &R::m_african,     &R::m_asian,      &R::m_caucasian,
                                                &R::m_noseWidth,   &R::m_noseLength, &R::m_noseBridge,
                                                &R::m_jawWidth,    &R::m_chinLength, &R::m_cheekbones,
                                                &R::m_lipFullness, &R::m_eyeSize,    &R::m_eyeTilt,
                                                &R::m_browHeight,  &R::m_earSize,    &R::m_bodyFat};
    return std::ranges::all_of(SHAPES, [&](float R::*shape) { return a.*shape == b.*shape; });
}

/// Whether two recipes wear clothes of the same shape and fabric.
bool sameClothes(const CharacterRecipe& a, const CharacterRecipe& b) {
    const auto alike = [](const GarmentDesign& one, const GarmentDesign& other) {
        return one.m_looseness == other.m_looseness && one.m_fabric == other.m_fabric;
    };
    return a.m_outer == b.m_outer && alike(a.m_outerDesign, b.m_outerDesign) && wornTop(a) == wornTop(b) &&
           wornBottom(a) == wornBottom(b) && a.m_footwear == b.m_footwear && alike(a.m_topDesign, b.m_topDesign) &&
           alike(a.m_bottomDesign, b.m_bottomDesign) && a.m_top == b.m_top &&
           std::ranges::equal(a.m_garments, b.m_garments, {}, &OwnGarment::m_name, &OwnGarment::m_name);
}

bool sameScalp(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_hairStyle == b.m_hairStyle && a.m_hairLength == b.m_hairLength && a.m_hairDensity == b.m_hairDensity &&
           a.m_recession == b.m_recession;
}

bool sameShortHair(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_beardStyle == b.m_beardStyle && a.m_beardLength == b.m_beardLength &&
           a.m_browThickness == b.m_browThickness && a.m_lashLength == b.m_lashLength && a.m_bodyHair == b.m_bodyHair;
}

bool hasMarks(const CharacterRecipe& recipe) {
    const auto isThere = [](const SkinMark& mark) { return mark.m_print.m_number != 0; };
    return std::ranges::any_of(recipe.m_tattoos, isThere) || std::ranges::any_of(recipe.m_scars, isThere);
}

/// Whether two recipes have the same marks on the skin.
bool sameMarks(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_tattoos == b.m_tattoos && a.m_scars == b.m_scars;
}

/// The two parts of the skin that have textures of their own, which are the sections of its mesh.
enum class SkinPart : std::uint8_t {
    BODY,
    HEAD,
    COUNT,
};

constexpr std::size_t SKIN_PARTS = static_cast<std::size_t>(SkinPart::COUNT);
/// The side of the texture of the veins, which stay sharp in it.
constexpr std::uint32_t VEIN_TEXELS = 1024;
constexpr std::size_t MUSCLE_PICTURE = static_cast<std::size_t>(SkinPicture::MUSCLES);

/// The sides of the textures of the skin in `quality`.
SkinSides skinSides(const ModelQuality& quality) {
    SkinSides sides{};
    sides.fill(quality.m_reliefTexels);
    sides[static_cast<std::size_t>(SkinSheet::BODY_COLOURS)] = quality.m_skinTexels;
    sides[static_cast<std::size_t>(SkinSheet::HEAD_COLOURS)] = quality.m_headTexels;
    sides[static_cast<std::size_t>(SkinSheet::HEAD_RELIEF)] = quality.m_headTexels;
    sides[static_cast<std::size_t>(SkinSheet::VEINS)] = VEIN_TEXELS;
    return sides;
}

class Stopwatch final {
public:
    [[nodiscard]] float milliseconds() const {
        return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m_start).count();
    }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

/// An accessory and the side it is on; the left one for what is on neither.
using SidedAccessory = std::pair<AccessoryKind, WornSide>;

SidedAccessory sidedOf(const WornAccessory& worn) {
    return {worn.m_kind, hasSides(worn.m_kind) ? worn.m_side : WornSide::LEFT};
}

}  // namespace

std::vector<Render::MaterialShaderSource> shaderSources() {
    std::vector<Render::MaterialShaderSource> sources;
    for (const std::span<const Render::MaterialShaderSource> family :
         {Junk::Shaders::HumanSkinVariants::sources(),
          Junk::Shaders::HumanEyeVariants::sources(),
          Junk::Shaders::HumanAccessoryVariants::sources(),
          Junk::Shaders::HumanAccessoryLeanVariants::sources(),
          Junk::Shaders::HumanSkinLeanVariants::sources(),
          Junk::Shaders::HumanHeadVariants::sources(),
          Junk::Shaders::HumanHeadLeanVariants::sources(),
          Junk::Shaders::HumanClothVariants::sources(),
          Junk::Shaders::HumanClothLeanVariants::sources(),
          Junk::Shaders::HumanHairVariants::sources(),
          Junk::Shaders::HumanHairCasterVariants::sources(),
          Junk::Shaders::CreatorGuideVariants::sources(),
          Junk::Shaders::CreatorItemVariants::sources(),
          Junk::Shaders::CreatorStudioVariants::sources()}) {
        sources.insert(sources.end(), family.begin(), family.end());
    }
    return sources;
}

ModelQuality modelQuality(Render::QualityTier tier) noexcept {
    switch (tier) {
        case Render::QualityTier::LOW:
            return {
                .m_isLean = true,
                .m_skinTexels = 1024,
                .m_headTexels = 1024,
                .m_reliefTexels = 1024,
                .m_clothTexels = 1024,
                .m_pictureTexels = 512,
                .m_garments = static_cast<std::size_t>(ClothSlot::COUNT),
                .m_anisotropy = 4};
        case Render::QualityTier::MEDIUM:
            break;
        case Render::QualityTier::HIGH:
            return {.m_reliefTexels = 2048, .m_clothTexels = 2048, .m_garments = 16, .m_anisotropy = 16};
    }
    return {};
}

struct CharacterModel::State {
    /// A material registered with the renderer.
    struct Look {
        std::shared_ptr<Render::Material> m_material{};
        Render::MaterialHandle m_handle{};
        /// Draws the same into shadow maps only, when `m_handle` draws for the camera only.
        Render::MaterialHandle m_shadow{};
    };

    /// A mesh in the scene that moves with a skin.
    struct Piece {
        std::unique_ptr<GpuMesh> m_mesh{};
        Render::Entity m_entity{};
        Render::SkinHandle m_skin{};
    };

    /// Strands of hair, drawn and as shadow casters: a table that holds them and the ribbons that look them up.
    struct Growth {
        std::unique_ptr<GpuTable> m_table{};
        Look m_look{};
        Look m_caster{};
        Piece m_piece{};
        std::uint32_t m_points = 0;
        /// As in the sheet the hair is drawn from.
        RibbonJoints m_joints{};
        /// The greatest width of a strand, in metres, and its width at the root as a share of that.
        float m_width = 0.0002f;
        float m_rootWidth = 1.0f;
        /// The material's `swing`, for strands that are as many as the hair has.
        Vec4 m_swing{};
        /// How far the head has moved at rest since the hair was grown on it.
        Vec3 m_carried{};
    };

    /// The hair on a head, and how far it reached before the clips in it were put there.
    struct CoveredHair {
        WornHair m_hair{};
        std::optional<HairCover> m_cover{};
    };

    /// Hair combed for a head, how it shades itself and the skin, and the sheets its strands are drawn from.
    struct LaidHair {
        WornHair m_hair{};
        std::optional<HairCover> m_cover{};
        HairShade m_shade{};
        StrandSheet m_strands{};
        StrandSheet m_fringe{};
    };

    struct Wardrobe {
        std::unique_ptr<Garment> m_garment{};
        /// The picture of a garment that is not painted after a design.
        std::shared_ptr<GpuTexture> m_albedo{};
        std::shared_ptr<GpuTexture> m_normals{};
        /// What a design is painted on: `cutTexture` and `panelTexture` of `ClothCanvas.slang`.
        std::shared_ptr<GpuTexture> m_cut{};
        std::shared_ptr<GpuTexture> m_panels{};
        /// The files `m_cut` is put together from, until both are there.
        std::optional<ColourImage> m_shade{};
        std::optional<ColourImage> m_zones{};
        /// How the nodes swing: how far each is from where the body carries it, then how it has turned.
        std::unique_ptr<GpuTable> m_sway{};
        Look m_look{};
    };

    /// What a designed garment is painted into, and the weave of its fabric.
    struct Dyed {
        std::unique_ptr<Canvas> m_canvas{};
        std::unique_ptr<GpuTexture> m_weave{};
        Fabric m_fabric = Fabric::COUNT;
        /// What was painted last, and on which garment.
        std::optional<GarmentDesign> m_design{};
        std::string_view m_garment{};
    };

    /// A picture for clothes, and its width over its height.
    struct Picture {
        std::unique_ptr<GpuTexture> m_texture{};
        float m_shape = 1.0f;
    };

    struct ForearmJoints {
        std::size_t m_elbow = 0;
        std::size_t m_wrist = 0;
    };

    /// The surfaces of the accessories in the scene, solid or of glass.
    struct Adornment {
        Look m_look{};
        Piece m_piece{};
        std::size_t m_vertices = 0;
        /// How many corners the triangles of each level have.
        std::array<std::size_t, 2> m_corners{};
    };

    /// A garment being put on.
    struct Dressed {
        const OutfitPiece* m_piece = nullptr;
        const Garment* m_garment = nullptr;
        FittedCloth m_fitted{};
        /// The skin under each of its points.
        std::vector<std::size_t> m_skin{};
    };

    State(
        Render::ForwardRenderer& renderer,
        const Render::MaterialShaderLibrary& library,
        Render::SceneGraph& scene,
        const BodySpace& space,
        const ModelQuality& quality,
        std::shared_ptr<SharedTextures> textures) :
            m_quality(quality),
            m_textures(textures != nullptr ? std::move(textures) : std::make_shared<SharedTextures>()),
            m_renderer(renderer),
            m_library(library),
            m_scene(scene),
            m_space(space),
            m_skinRings(space.surface().surfaceSize(), space.surface().corners()) {
    }

    ~State() {
        clearPiece(m_bodyPiece);
        clearPiece(m_eyePiece);
        for (Piece& piece : m_clothes) {
            clearPiece(piece);
        }
        for (Adornment* adornment : {&m_solids, &m_glasses}) {
            clearPiece(adornment->m_piece);
            clearLook(adornment->m_look);
        }
        clearGrowth(m_scalp);
        std::ranges::for_each(m_short, [this](Growth& growth) { clearGrowth(growth); });
        clearGrowth(m_fringe);
        if (!m_bodySkin.isNull()) {
            m_renderer.removeSkin(m_bodySkin);
        }
        std::ranges::for_each(m_skinLooks, [this](Look& look) { clearLook(look); });
        clearLook(m_eyeLook);
        for (auto& [name, worn] : m_wardrobe) {
            clearLook(worn.m_look);
        }
        m_scene.destroyEntity(m_root);
        for (const Rhi::SamplerHandle sampler : {m_wrapping, m_clamping}) {
            if (!sampler.isNull()) {
                m_renderer.device().release(sampler);
            }
        }
    }

    void clearLook(Look& look) {
        for (const Render::MaterialHandle handle : {look.m_handle, look.m_shadow}) {
            if (!handle.isNull()) {
                m_renderer.removeMaterial(handle);
            }
        }
        look = {};
    }

    void clearPiece(Piece& piece) {
        if (!piece.m_entity.isNull()) {
            m_scene.destroyEntity(piece.m_entity);
        }
        if (!piece.m_skin.isNull()) {
            m_renderer.removeSkin(piece.m_skin);
        }
        piece = {};
    }

    void clearGrowth(Growth& growth) {
        clearPiece(growth.m_piece);
        clearLook(growth.m_look);
        clearLook(growth.m_caster);
        growth.m_table = nullptr;
        growth.m_points = 0;
    }

    bool createSamplers() {
        const auto create = [&](Rhi::AddressMode mode, Rhi::SamplerHandle& out) {
            const auto sampler = m_renderer.device().createSampler(
                {.m_label = "creator",
                 .m_addressModeU = mode,
                 .m_addressModeV = mode,
                 .m_magFilter = Rhi::FilterMode::LINEAR,
                 .m_minFilter = Rhi::FilterMode::LINEAR,
                 .m_mipmapFilter = Rhi::FilterMode::LINEAR,
                 .m_maxAnisotropy = m_quality.m_anisotropy});
            if (sampler) {
                out = sampler.value();
            }
            return static_cast<bool>(sampler);
        };
        return create(Rhi::AddressMode::REPEAT, m_wrapping) && create(Rhi::AddressMode::CLAMP_TO_EDGE, m_clamping);
    }

    [[nodiscard]] bool createLook(
        Look& look,
        std::string_view family,
        std::span<const Render::MaterialTexture> textures,
        std::span<const Render::MaterialSampler> samplers,
        const Render::MaterialOptions& options) {
        clearLook(look);
        const auto features = m_library.supportedFeatures(family);
        const Render::MaterialShaderVariant* variant = m_library.find(family, features);
        const std::shared_ptr<const Render::MaterialShader> shader =
            variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
        if (shader == nullptr) {
            JUNK_LOG_ERROR(TAG, "createLookFailed: reason=shader, family=", family);
            return false;
        }
        look.m_material = Render::Material::create(
            m_renderer.device(), shader, {.m_label = family, .m_textures = textures, .m_samplers = samplers});
        const std::optional<Render::MaterialHandle> handle =
            look.m_material == nullptr ? std::nullopt : m_renderer.addMaterial(look.m_material, options);
        if (!handle.has_value()) {
            JUNK_LOG_ERROR(TAG, "createLookFailed: reason=material, family=", family);
            return false;
        }
        look.m_handle = *handle;
        return true;
    }

    /// Lets the parts of `castingParts` draw `look`, which `createLook` made with `isDoubleSided`.
    [[nodiscard]] bool createShadowLook(Look& look, bool isDoubleSided) {
        const std::optional<Render::MaterialHandle> handle = m_renderer.addMaterial(
            look.m_material, {.m_doubleSided = isDoubleSided, .m_use = Render::SurfaceUse::SHADOWS});
        look.m_shadow = handle.value_or(Render::MaterialHandle{});
        return handle.has_value();
    }

    /// The parts of a mesh that shows `look` to the camera in full detail and casts its shadow at the coarsest level.
    [[nodiscard]] static std::array<GpuMesh::Part, 2> castingParts(const Look& look) {
        return {GpuMesh::Part{.m_material = look.m_handle}, {.m_material = look.m_shadow, .m_isCoarse = true}};
    }

    static void set(Look& look, std::string_view name, const Vec4& value) {
        if (look.m_material != nullptr && !look.m_material->setParameter(name, value)) {
            JUNK_LOG_ERROR(TAG, "setParameterFailed: name=", name);
        }
    }

    static void upload(Look& look) {
        if (look.m_material != nullptr && !look.m_material->upload()) {
            JUNK_LOG_ERROR(TAG, "uploadFailed: reason=device");
        }
    }

    [[nodiscard]] Render::Entity addEntity(const Transform& local, Render::Entity parent) {
        const std::optional<Render::Entity> entity = m_scene.createEntity(local, parent);
        if (!entity.has_value()) {
            JUNK_LOG_ERROR(TAG, "addEntityFailed: reason=full");
            return {};
        }
        return *entity;
    }

    /// Puts `mesh` in the scene as `piece`, moved by `joints`, or by the body's joints when there are none.
    bool placePiece(Piece& piece, std::unique_ptr<GpuMesh> mesh, const Render::Skin& skin, Render::SkinHandle owned) {
        clearPiece(piece);
        if (mesh == nullptr) {
            return false;
        }
        piece.m_entity = addEntity({}, m_root);
        piece.m_skin = owned;
        piece.m_mesh = std::move(mesh);
        return m_scene.setComponent(piece.m_entity, skin) &&
               m_scene.setComponent(piece.m_entity, piece.m_mesh->drawing());
    }

    void showLevel(Piece& piece, std::size_t level) {
        if (piece.m_mesh != nullptr) {
            piece.m_mesh->setLevel(level);
            m_scene.setComponent(piece.m_entity, piece.m_mesh->drawing());
        }
    }

    /// How many pixels a metre of the character covers in a picture of `detail`.
    [[nodiscard]] static float pixelsOf(const ModelDetail& detail) {
        return detail.m_pixelsPerMetre / std::max(detail.m_distance, 0.05f);
    }

    /// How many times wider the strands of the head are where only a `share` of them is drawn, so that the hair looks
    /// as full.
    [[nodiscard]] static float widerFor(float share) {
        return std::pow(share, -WIDER);
    }

    /// The share of the head's strands that is drawn. From afar, where a strand is thinner than a pixel and only some
    /// would be drawn, only those are.
    [[nodiscard]] float strandShare(const ModelDetail& detail) const {
        const float covered = m_scalp.m_width * HAIR_BUNDLE * pixelsOf(detail) * widerFor(detail.m_hair);
        return evenShare(detail.m_hair * std::clamp(covered * SPARE_STRANDS, FEWEST_STRANDS, 1.0f));
    }

    /// The level of detail of skin and clothes where a metre covers `pixels`.
    [[nodiscard]] static std::size_t surfaceLevel(float pixels) {
        return pixels < FINE_FROM ? 1 : 0;
    }

    /// The level of detail of ribbons of hair where a metre covers `pixels`.
    [[nodiscard]] static std::size_t ribbonLevel(float pixels) {
        const auto fine = std::ranges::find_if(
            RIBBON_LEVELS.rbegin(), RIBBON_LEVELS.rend(), [&](float stray) { return stray * pixels < STRAY_PIXELS; });
        return static_cast<std::size_t>(RIBBON_LEVELS.rend() - fine) - 1;
    }

    /// How much work it is to draw the character as `detail` says into a picture of `picture` pixels.
    [[nodiscard]] float work(const ModelDetail& detail, float picture) const {
        const float size = pixelsOf(detail);
        const auto triangles = [](const Piece& piece, std::size_t level) {
            return piece.m_mesh == nullptr ? 0.0f : static_cast<float>(piece.m_mesh->trianglesAt(level));
        };
        float surfaces = triangles(m_bodyPiece, surfaceLevel(size));
        for (const Piece& piece : m_clothes) {
            surfaces += triangles(piece, surfaceLevel(size));
        }
        surfaces += triangles(m_solids.m_piece, surfaceLevel(size)) + triangles(m_glasses.m_piece, surfaceLevel(size));
        float ribbons = triangles(m_fringe.m_piece, ribbonLevel(size)) +
                        triangles(m_scalp.m_piece, ribbonLevel(size)) * strandShare(detail);
        for (const Growth& growth : m_short) {
            ribbons += triangles(growth.m_piece, ribbonLevel(size));
        }
        const float covered = std::min(COVERED_SQUARE_METRES * size * size, COVERED_SHARE * picture);
        return surfaces * SURFACE_WORK + ribbons * RIBBON_WORK + covered * COVERED_WORK + picture * PIXEL_WORK;
    }

    /// Chooses the levels of detail for the character's size in the picture.
    void applyDetail() {
        const float size = pixelsOf(m_detail);
        showLevel(m_bodyPiece, surfaceLevel(size));
        std::ranges::for_each(m_clothes, [&](Piece& piece) { showLevel(piece, surfaceLevel(size)); });
        showLevel(m_solids.m_piece, surfaceLevel(size));
        showLevel(m_glasses.m_piece, surfaceLevel(size));
        const auto curve = [&](Growth& growth) { showLevel(growth.m_piece, ribbonLevel(size)); };
        curve(m_scalp);
        curve(m_fringe);
        std::ranges::for_each(m_short, curve);
        if (m_scalp.m_piece.m_mesh != nullptr) {
            m_scalp.m_piece.m_mesh->setShare(strandShare(m_detail));
        }
        if (m_recipe.has_value()) {
            colourHair(*m_recipe);
        }
    }

    [[nodiscard]] Render::SkinHandle addSkin(std::span<const Vec3> rests) {
        Render::SkinDefinition definition;
        for (const Vec3& rest : rests) {
            const Vec3 reach{JOINT_REACH, JOINT_REACH, JOINT_REACH};
            definition.m_inverseBindMatrices.push_back(Mat4::translation(rest * -1.0f));
            definition.m_jointBounds.push_back({rest - reach, rest + reach});
        }
        const std::optional<Render::SkinHandle> handle = m_renderer.addSkin(definition);
        if (!handle.has_value()) {
            JUNK_LOG_ERROR(TAG, "addSkinFailed: reason=rejected, joints=", rests.size());
            return {};
        }
        return *handle;
    }

    bool createSkeleton() {
        m_root = addEntity({}, {});
        const std::span<const std::int16_t> parents = m_space.jointParents();
        for (std::size_t joint = 0; joint < parents.size(); ++joint) {
            const Render::Entity parent =
                parents[joint] < 0 ? m_root : m_joints[static_cast<std::size_t>(parents[joint])];
            m_joints.push_back(addEntity({}, parent));
        }
        return std::ranges::none_of(m_joints, [](Render::Entity joint) { return joint.isNull(); });
    }

    /// What `recipe` wears, as far as its garments have arrived.
    [[nodiscard]] std::vector<OutfitPiece> outfit(const CharacterRecipe& recipe) const {
        return outfitOf(recipe, [&](const std::string& files) {
            const auto worn = m_wardrobe.find(files);
            return worn != m_wardrobe.end() && worn->second.m_garment != nullptr ? worn->second.m_garment->wear()
                                                                                 : nullptr;
        });
    }

    [[nodiscard]] float standsOffShoulders(const CharacterRecipe& recipe) const {
        return Creator::standsOffShoulders(outfit(recipe));
    }

    /// Notes that the garment whose files are `name` is wanted.
    void keepGarment(const std::string& name) {
        std::erase(m_garmentsKept, name);
        m_garmentsKept.push_back(name);
    }

    /// Lets go of the garments that have not been wanted for longest when there are too many. The `worn` ones must have
    /// been noted last.
    void dropGarments(std::size_t worn) {
        while (m_garmentsKept.size() > std::max(m_quality.m_garments, worn)) {
            const std::string oldest = m_garmentsKept.front();
            m_garmentsKept.erase(m_garmentsKept.begin());
            clearLook(m_wardrobe[oldest].m_look);
            m_wardrobe.erase(oldest);
            std::erase_if(m_given, [&](const std::string& name) {
                return name.starts_with(oldest) && (name[oldest.size()] == '.' || name[oldest.size()] == '_');
            });
        }
    }

    bool addGarmentFile(std::string_view name, const std::vector<std::byte>& bytes) {
        const auto ending =
            std::ranges::find_if(GARMENT_ENDINGS, [&](std::string_view end) { return name.ends_with(end); });
        if (ending == GARMENT_ENDINGS.end()) {
            return false;
        }
        const std::string garment(name.substr(0, name.size() - ending->size()));
        keepGarment(garment);
        Wardrobe& worn = m_wardrobe[garment];
        if (*ending == SHAPE_ENDING) {
            const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(bytes);
            worn.m_garment = arrays == nullptr
                                 ? nullptr
                                 : Garment::create(*arrays, m_body.m_cage.size(), m_space.surface().surfaceSize());
            return worn.m_garment != nullptr;
        }
        const auto uploaded = [&](GpuTexture::Kind kind, GpuTexture::Levels levels) {
            return shared(name, bytes, m_quality.m_pictureTexels, kind, levels);
        };
        if (*ending == NORMAL_ENDING) {
            worn.m_normals = uploaded(GpuTexture::Kind::PAIRS, GpuTexture::Levels::ALL);
            return worn.m_normals != nullptr;
        }
        if (*ending == DIFFUSE_ENDING) {
            worn.m_albedo = uploaded(GpuTexture::Kind::COLOUR, GpuTexture::Levels::ALL);
            return worn.m_albedo != nullptr;
        }
        if (*ending == PANELS_ENDING) {
            worn.m_panels = uploaded(GpuTexture::Kind::VALUES, GpuTexture::Levels::FIRST);
            return worn.m_panels != nullptr;
        }
        std::optional<ColourImage> image = decodeImage(bytes, m_quality.m_pictureTexels, false);
        if (!image.has_value()) {
            return false;
        }
        (*ending == SHADE_ENDING ? worn.m_shade : worn.m_zones) = std::move(image);
        return !worn.m_shade.has_value() || !worn.m_zones.has_value() || cutOut(garment, worn);
    }

    /// Reads the garment in the file `name` that a game brought, with its pictures.
    bool addOwnGarment(std::string_view name, std::vector<std::byte> bytes) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        std::unique_ptr<Garment> garment =
            arrays == nullptr ? nullptr
                              : Garment::create(*arrays, m_body.m_cage.size(), m_space.surface().surfaceSize());
        if (garment == nullptr || garment->wear() == nullptr) {
            JUNK_LOG_ERROR(TAG, "addOwnGarmentFailed: reason=notAGarment, name=", name);
            return false;
        }
        const std::string files(name.substr(0, name.size() - std::min(name.size(), SHAPE_ENDING.size())));
        const auto picture = [&](std::string_view array) { return std::as_bytes(arrays->array<std::uint8_t>(array)); };
        Wardrobe worn{.m_garment = std::move(garment)};
        worn.m_albedo = shared(
            files + "_colours",
            picture(OWN_COLOURS),
            m_quality.m_pictureTexels,
            GpuTexture::Kind::COLOUR,
            GpuTexture::Levels::ALL);
        worn.m_normals = m_textures->obtain(files + "_detail", [&]() -> std::unique_ptr<GpuTexture> {
            std::optional<ColourImage> normals = decodeImage(picture(OWN_NORMALS), m_quality.m_pictureTexels, false);
            const std::optional<ColourImage> finish =
                decodeImage(picture(OWN_FINISH), m_quality.m_pictureTexels, false);
            const std::optional<ColourImage> detail =
                normals.has_value() && finish.has_value() ? detailImage(std::move(*normals), *finish) : std::nullopt;
            return detail.has_value() ? GpuTexture::create(m_renderer.device(), name, *detail, GpuTexture::Kind::VALUES)
                                      : nullptr;
        });
        if (worn.m_albedo == nullptr || worn.m_normals == nullptr) {
            JUNK_LOG_ERROR(TAG, "addOwnGarmentFailed: reason=pictures, name=", name);
            return false;
        }
        keepGarment(files);
        clearLook(m_wardrobe[files].m_look);
        m_wardrobe[files] = std::move(worn);
        return true;
    }

    /// The texture of the image file `name`, which holds `bytes`, halved until it is no higher than `highest` texels;
    /// the one other characters have when there is one.
    [[nodiscard]] std::shared_ptr<GpuTexture> shared(
        std::string_view name,
        std::span<const std::byte> bytes,
        std::uint32_t highest,
        GpuTexture::Kind kind,
        GpuTexture::Levels levels) {
        return m_textures->obtain(name, [&]() -> std::unique_ptr<GpuTexture> {
            const std::optional<ColourImage> image = decodeImage(bytes, highest, kind == GpuTexture::Kind::COLOUR);
            return image.has_value() ? GpuTexture::create(m_renderer.device(), name, *image, kind, levels) : nullptr;
        });
    }

    /// Puts the light and dark of a garment and its zones together into one texture.
    bool cutOut(const std::string& garment, Wardrobe& worn) {
        worn.m_cut = m_textures->obtain(garment + "_cut", [&]() -> std::unique_ptr<GpuTexture> {
            const std::optional<ColourImage> cut = cutImage(std::move(*worn.m_zones), *worn.m_shade);
            return cut.has_value()
                       ? GpuTexture::create(
                             m_renderer.device(), "cut", *cut, GpuTexture::Kind::VALUES, GpuTexture::Levels::FIRST)
                       : nullptr;
        });
        worn.m_zones.reset();
        worn.m_shade.reset();
        return worn.m_cut != nullptr;
    }

    bool addPictureFile(std::string_view name, const std::vector<std::byte>& bytes) {
        std::optional<ColourImage> image = decodeImage(bytes);
        if (!image.has_value()) {
            return false;
        }
        premultiply(*image);
        Picture& picture = m_pictures[std::string(name)];
        picture.m_texture = GpuTexture::create(m_renderer.device(), name, *image, GpuTexture::Kind::COLOUR);
        picture.m_shape = static_cast<float>(image->m_width) / static_cast<float>(image->m_height);
        return picture.m_texture != nullptr;
    }

    bool addHairFile(std::string_view name, std::vector<std::byte> bytes) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        if (arrays == nullptr) {
            return false;
        }
        if (name == HEAD_FILE) {
            m_headSpace = HeadSpace::create(*arrays, m_space.surface().surfaceSize());
            return m_headSpace != nullptr;
        }
        for (std::uint32_t index = 0; index < static_cast<std::uint32_t>(HairStyle::COUNT); ++index) {
            const auto style = static_cast<HairStyle>(index);
            if (name == std::string(HAIR_DIRECTORY) + std::string(hairFile(style)) + ".mdca") {
                std::unique_ptr<Hairdo> hairdo = Hairdo::create(*arrays, style, m_scalpHairs);
                const bool read = hairdo != nullptr;
                m_hairdos[style] = std::move(hairdo);
                return read;
            }
        }
        return false;
    }

    /// Makes the texture that the garment of `slot` is painted into, and the one that holds the weave of its fabric.
    bool prepareDye(Dyed& dyed) {
        if (dyed.m_canvas == nullptr) {
            dyed.m_canvas = Canvas::create(
                *m_clothBrush, "cloth", m_quality.m_clothTexels, m_quality.m_clothTexels, sizeof(ClothPaint));
        }
        if (dyed.m_weave == nullptr) {
            dyed.m_weave =
                GpuTexture::create(m_renderer.device(), "weave", weaveTile(Fabric::COTTON), GpuTexture::Kind::VALUES);
        }
        return dyed.m_canvas != nullptr && dyed.m_weave != nullptr;
    }

    bool prepareCloth(const OutfitPiece& piece, Wardrobe& worn) {
        Dyed* const dyed = piece.m_isDesigned ? &m_dyed[piece.m_place] : nullptr;
        if (dyed != nullptr && !prepareDye(*dyed)) {
            return false;
        }
        if (worn.m_look.m_material != nullptr) {
            return true;
        }
        const ClothNodes* nodes = worn.m_garment->nodes();
        const std::size_t columns = std::max(nodes == nullptr ? 0 : nodes->m_nodes.size(), THIGHS * LIMB_TEXELS * 2);
        worn.m_sway = GpuTable::create(m_renderer.device(), "sway", static_cast<std::uint32_t>(columns), SWAY_ROWS);
        if (worn.m_sway == nullptr || !worn.m_sway->write(std::vector<HalfTexel>(columns * SWAY_ROWS))) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"swayTexture", worn.m_sway->view()},
            Render::MaterialTexture{"albedoTexture", dyed != nullptr ? dyed->m_canvas->view() : worn.m_albedo->view()},
            Render::MaterialTexture{"weaveTexture", dyed != nullptr ? dyed->m_weave->view() : m_noWeave->view()},
            Render::MaterialTexture{"normalTexture", worn.m_normals->view()}};
        const std::array samplers{Render::MaterialSampler{"clothSampler", m_wrapping}};
        if (!createLook(
                worn.m_look,
                m_quality.m_isLean ? "HumanClothLean" : "HumanCloth",
                textures,
                samplers,
                {.m_doubleSided = true, .m_use = Render::SurfaceUse::CAMERA}) ||
            !createShadowLook(worn.m_look, true)) {
            return false;
        }
        if (dyed == nullptr) {
            finish(worn, lookOf(piece, *worn.m_garment));
        }
        return true;
    }

    /// The numbers that `piece`, whose shape is `garment` and which is not painted after a design, is drawn with.
    [[nodiscard]] ClothLook lookOf(const OutfitPiece& piece, const Garment& garment) const {
        return piece.isOwn()
                   ? picturedLook(piece.m_tint)
                   : clothLook(piece.m_cloth, garment.panels().m_side, piece.is(Slot::TEETH) ? m_mouthDarkness : 0.0f);
    }

    /// Makes the cloth of `worn` look like `look`.
    static void finish(Wardrobe& worn, const ClothLook& look) {
        set(worn.m_look, "weave", look.m_weave);
        set(worn.m_look, "finish", look.m_finish);
        set(worn.m_look, "tint", look.m_tint);
        upload(worn.m_look);
    }

    /// Paints the clothes after their designs, those that have changed, and colours those that bring their own
    /// pictures.
    bool dye(const CharacterRecipe& recipe) {
        bool painted = true;
        m_outfit = outfit(recipe);
        for (const Slot slot : DESIGNED_CLOTHES) {
            const auto piece = std::ranges::find_if(m_outfit, [&](const OutfitPiece& one) { return one.is(slot); });
            Dyed& dyed = m_dyed[static_cast<std::size_t>(slot)];
            const GarmentDesign& design = designOf(slot, recipe);
            if (piece == m_outfit.end()) {
                dyed.m_design.reset();
                continue;
            }
            if (dyed.m_garment == piece->m_files && dyed.m_design.has_value() && samePaint(*dyed.m_design, design)) {
                continue;
            }
            Wardrobe& worn = m_wardrobe[piece->m_files];
            if (dyed.m_fabric != design.m_fabric) {
                painted = dyed.m_weave->write(weaveLevels(design.m_fabric)) && painted;
                dyed.m_fabric = design.m_fabric;
            }
            finish(worn, clothLook(fabricLook(design), worn.m_garment->panels().m_side, 0.0f));
            painted = paintCloth(dyed, worn, design) && painted;
            dyed.m_garment = piece->m_files;
            dyed.m_design = design;
        }
        for (const OutfitPiece& piece : m_outfit) {
            if (piece.isOwn()) {
                Wardrobe& worn = m_wardrobe[piece.m_files];
                finish(worn, lookOf(piece, *worn.m_garment));
            }
        }
        dropPictures(recipe);
        return painted;
    }

    bool paintCloth(const Dyed& dyed, const Wardrobe& worn, const GarmentDesign& design) const {
        const GarmentPanels& panels = worn.m_garment->panels();
        const std::array cut{worn.m_cut->view(), worn.m_panels->view()};
        return dyed.m_canvas->paint(bytesOf(paintFor(design, panels)), cut, printsOn(design, panels, cut));
    }

    /// The pictures of `design` on a garment with `panels`, whose `cutTexture` and `panelTexture` are `cut`.
    [[nodiscard]] std::vector<CanvasPrint> printsOn(
        const GarmentDesign& design,
        const GarmentPanels& panels,
        std::span<const Rhi::TextureViewHandle> cut) const {
        std::vector<CanvasPrint> prints;
        for (const ClothPicture& laid : design.m_pictures) {
            const Picture* const picture = pictureOf(laid.m_print);
            if (picture != nullptr) {
                prints.push_back(
                    {.m_brush = m_printBrush.get(),
                     .m_uniforms = bytesOf(paintFor(laid, design, panels, picture->m_shape)),
                     .m_sources = {cut[0], cut[1], picture->m_texture->view()}});
            }
        }
        return prints;
    }

    /// The picture `print` shows, `nullptr` when there is none or it has not arrived.
    [[nodiscard]] const Picture* pictureOf(const Print& print) const {
        const auto picture = print.m_number != 0 ? m_pictures.find(pictureFile(print)) : m_pictures.end();
        return picture != m_pictures.end() && picture->second.m_texture != nullptr ? &picture->second : nullptr;
    }

    template <typename Uniforms>
    [[nodiscard]] static std::vector<std::byte> bytesOf(const Uniforms& uniforms) {
        const std::span<const std::byte> bytes = std::as_bytes(std::span(&uniforms, 1));
        return {bytes.begin(), bytes.end()};
    }

    [[nodiscard]] static std::string pictureFile(const Print& print) {
        return std::string(PICTURE_DIRECTORY) + std::to_string(print.m_number);
    }

    /// The files of the pictures on the clothes and the skin of `recipe`.
    [[nodiscard]] static std::vector<std::string> picturesOf(const CharacterRecipe& recipe) {
        std::vector<std::string> files;
        const auto add = [&](const Print& print) {
            if (print.m_number != 0) {
                files.push_back(pictureFile(print));
            }
        };
        for (const Slot slot : DESIGNED_CLOTHES) {
            for (const ClothPicture& picture : designOf(slot, recipe).m_pictures) {
                add(picture.m_print);
            }
        }
        for (const SkinMark& tattoo : recipe.m_tattoos) {
            add(tattoo.m_print);
        }
        return files;
    }

    /// Lets go of the pictures that are not on the clothes or the skin of `recipe`.
    void dropPictures(const CharacterRecipe& recipe) {
        const std::vector<std::string> worn = picturesOf(recipe);
        const auto isWorn = [&](const std::string& name) { return std::ranges::find(worn, name) != worn.end(); };
        std::erase_if(m_pictures, [&](const auto& picture) { return !isWorn(picture.first); });
        std::erase_if(
            m_given, [&](const std::string& name) { return name.starts_with(PICTURE_DIRECTORY) && !isWorn(name); });
    }

    /// The vertices of `garment` as `fitted`.
    [[nodiscard]] static std::vector<std::byte> clothVertices(const Garment& garment, const FittedCloth& fitted) {
        const RefinedSurface& surface = garment.surface();
        const SurfaceShape& shape = fitted.m_shape;
        const std::vector<Vec4> tangents = surface.tangents(shape);
        std::vector<ClothVertex> vertices(surface.sources().size());
        for (std::size_t at = 0; at < vertices.size(); ++at) {
            const std::uint32_t source = surface.sources()[at];
            const SkinVertex skin = vertexOf(surface, shape, tangents[at], at, source);
            const NodeInfluences& nodes = garment.nodeInfluences()[source];
            vertices[at] = {
                .m_position = skin.m_position,
                .m_normal = skin.m_normal,
                .m_tangent = skin.m_tangent,
                .m_uv = skin.m_uv,
                .m_influences = skin.m_influences,
                .m_skin = garment.skinUnder()[source],
                .m_nodes = nodes.m_nodes,
                .m_nodeWeights = nodes.m_weights,
                .m_fit = {
                    share(fitted.m_gaps[source] / ClothLayers::NEAR),
                    share(fitted.m_behind[source]),
                    share(nodes.m_isSleeve ? 1.0f : 0.0f),
                    share(!fitted.m_isHeld.empty() && fitted.m_isHeld[source] ? 1.0f : 0.0f)}};
        }
        const std::span<const std::byte> bytes = std::as_bytes(std::span(vertices));
        return {bytes.begin(), bytes.end()};
    }

    [[nodiscard]] static SkinVertex vertexOf(
        const RefinedSurface& surface,
        const SurfaceShape& shape,
        const Vec4& tangent,
        std::size_t at,
        std::uint32_t source) {
        const Vec2 uv = surface.uvs(shape)[at];
        return {
            .m_position = shape.m_positions[source],
            .m_normal = packed(shape.m_normals[source], 0.0f),
            .m_tangent = packed(tangent.xyz(), tangent.w),
            .m_uv =
                {static_cast<std::uint16_t>(std::lround(uv.x * 65535.0f)),
                 static_cast<std::uint16_t>(std::lround(uv.y * 65535.0f))},
            .m_influences = surface.influences()[source]};
    }

    /// The motion of `garment`, which hangs as `shape`, may move inwards by `gaps` and gives way
    /// to the `thighs`.
    [[nodiscard]] static ClothMotion swayOf(
        const Garment& garment,
        const SurfaceShape& shape,
        std::span<const float> gaps,
        std::span<const ClothLimb> thighs,
        const ClothFeel& feel) {
        if (garment.nodes() == nullptr) {
            return {};
        }
        std::vector<float> nodeGaps;
        for (const ClothNodes::Node& node : garment.nodes()->m_nodes) {
            nodeGaps.push_back(gaps[node.m_vertex]);
        }
        return {*garment.nodes(), shape, garment.surface().influences(), std::move(nodeGaps), thighs, feel};
    }

    /// Whether the garment of `shape` ends well above the knee of `thigh`.
    [[nodiscard]] static bool isShort(const SurfaceShape& shape, const ClothLimb& thigh) {
        const float lowest = std::ranges::min(shape.m_positions, {}, &Vec3::y).y;
        return thigh.m_from.y - lowest < (thigh.m_from.y - thigh.m_to.y) * SHORT_OF_THE_KNEE;
    }

    /// Hands how the clothes swing to the device.
    void showSway() {
        for (std::size_t place = 0; place < PLACES; ++place) {
            const SoftMotion::Cloth& cloth = m_soft->cloth(place);
            const ClothMotion& motion = cloth.m_motion;
            if (m_shownCloth[place].empty() || motion.size() == 0) {
                continue;
            }
            GpuTable& table = *m_wardrobe[m_shownCloth[place]].m_sway;
            const std::size_t columns = table.width();
            std::vector<HalfTexel> texels(columns * SWAY_ROWS);
            const auto put = [&](std::size_t row, std::size_t column, const Vec3& value, float last) {
                texels[row * columns + column] = {halfOf(value.x), halfOf(value.y), halfOf(value.z), halfOf(last)};
            };
            for (std::size_t node = 0; node < motion.size(); ++node) {
                put(0, node, motion.swung(node), 0.0f);
                put(1, node, motion.leant(node), 0.0f);
            }
            const std::array<float, THIGHS> taken = m_soft->takesAlong(place);
            for (std::size_t side = 0; side < cloth.m_thighs.size(); ++side) {
                const ClothLimb& resting = cloth.m_thighs[side];
                const std::size_t column = side * LIMB_TEXELS;
                put(2, column, resting.m_from, resting.m_fromRadius);
                put(2, column + 1, resting.m_to, resting.m_toRadius);
                put(2,
                    column + THIGHS * LIMB_TEXELS,
                    Vec3{static_cast<float>(m_soft->joints().m_hips[side]), taken[side], 0.0f},
                    0.0f);
                put(2,
                    column + THIGHS * LIMB_TEXELS + 1,
                    Vec3{static_cast<float>(m_soft->joints().m_knees[side]), 0.0f, 0.0f},
                    0.0f);
            }
            table.write(texels);
        }
    }

    /// Hands how the muscles contract and shake to the device.
    void showMuscles() {
        const MuscleMotion& muscles = m_soft->muscles();
        const std::size_t count = muscles.size();
        std::vector<HalfTexel> texels(count * MUSCLE_ROWS);
        for (std::size_t muscle = 0; muscle < count; ++muscle) {
            const Vec3 behind = muscles.behind(muscle);
            texels[muscle] = {halfOf(behind.x), halfOf(behind.y), halfOf(behind.z), halfOf(muscles.swelling(muscle))};
            texels[count + muscle] = {halfOf(muscles.bunching(muscle)), halfOf(muscles.tension(muscle)), 0, 0};
        }
        m_flexing->write(texels);
    }

    /// Fills the veins as the body works. The heart is at the height `heart` in the world.
    void fillVeins(float heart) {
        Look& look = skinLookOf(SkinPart::BODY);
        set(look,
            "veins",
            m_skinColours.m_veins + Vec4{m_skinColours.m_veins.y * m_soft->muscles().exertion(), 0.0f, heart, 0.0f});
        upload(look);
    }

    /// The thighs, as thick as `layers`.
    [[nodiscard]] std::vector<ClothLimb> thighsOf(const ClothLayers& layers) const {
        std::vector<ClothLimb> thighs;
        const SoftMotion::Joints& joints = m_soft->joints();
        for (std::size_t side = 0; side < THIGHS; ++side) {
            thighs.push_back(layers.limb(m_body.m_joints[joints.m_hips[side]], m_body.m_joints[joints.m_knees[side]]));
        }
        return thighs;
    }

    /// Where in the world the origin of the character's space is, with its soles on the floor.
    [[nodiscard]] Vec3 stands() const {
        return m_place.m_position + Vec3{0.0f, m_lift, 0.0f};
    }

    /// Stands the character on the soles of `surface`.
    void standOn(const SurfaceShape& surface) {
        m_soles = solesOf(surface.m_positions, {m_body.m_joints[m_footJoints[0]], m_body.m_joints[m_footJoints[1]]});
        m_lift = -m_soles.ground();
    }

    /// Whether the skin's point `vertex` is on a wrist that a sleeve is pushed up from.
    [[nodiscard]] bool isBare(std::size_t vertex) const {
        const Vec3& skin = m_body.m_surface.m_positions[vertex];
        return std::ranges::any_of(m_sleeves, [&](const PushedSleeve& sleeve) { return sleeve.bares(skin); });
    }

    void pushSleeves(SurfaceShape& shape, const Garment& garment) const {
        if (m_sleeves.empty()) {
            return;
        }
        std::vector<bool> isSleeve;
        for (const NodeInfluences& nodes : garment.nodeInfluences()) {
            isSleeve.push_back(nodes.m_isSleeve);
        }
        for (const PushedSleeve& sleeve : m_sleeves) {
            sleeve.push(shape.m_positions, isSleeve);
        }
        garment.surface().shade(shape);
    }

    [[nodiscard]] const Garment& garmentOf(const OutfitPiece& piece) const {
        return *m_wardrobe.at(piece.m_files).m_garment;
    }

    /// Whether `piece` makes room for what is worn on the wrists.
    [[nodiscard]] static bool isPushed(const OutfitPiece& piece) {
        return piece.m_wear.isFrom(ClothLayer::TOP) && !piece.m_wear.m_parts.has(BodyPart::HANDS);
    }

    /// What the clothes worn hide of each other. Also notes the skin under them and under what is worn on the hands.
    [[nodiscard]] OutfitCover coverOf() {
        m_under.assign(m_space.surface().surfaceSize(), false);
        m_gloved = m_under;
        m_gauntleted = m_under;
        std::vector<OutfitCover::Cloth> clothes;
        for (const OutfitPiece& piece : m_outfit) {
            const Garment& garment = garmentOf(piece);
            const bool isTeeth = piece.is(Slot::TEETH);
            std::vector<bool> under(m_under.size(), false);
            for (std::size_t vertex = 0; vertex < under.size() && !isTeeth; ++vertex) {
                under[vertex] = garment.liesOver(vertex) && !(isPushed(piece) && isBare(vertex));
                m_under[vertex] = m_under[vertex] || under[vertex];
                const bool isGloved = under[vertex] && piece.m_wear.m_parts.has(BodyPart::HANDS);
                m_gloved[vertex] = m_gloved[vertex] || isGloved;
                m_gauntleted[vertex] = m_gauntleted[vertex] || (isGloved && piece.m_wear.isFrom(ClothLayer::TOP));
            }
            clothes.push_back(
                {.m_under = std::move(under), .m_wear = piece.m_wear, .m_isStiff = isTeeth || garment.isFootwear()});
        }
        return {m_skinRings, std::move(clothes)};
    }

    /// How the piece `index` of the outfit keeps from the skin.
    [[nodiscard]] GarmentFit fitOf(std::size_t index, const CharacterRecipe& recipe) const {
        const OutfitPiece& piece = m_outfit[index];
        const auto others = std::span(m_outfit).subspan(index + 1);
        GarmentFit fit{.m_least = LEAST_OFF_SKIN};
        if (piece.isOwn()) {
            fit.m_least = std::min(piece.m_wear.m_clearance, LEAST_OFF_SKIN);
        } else if (piece.m_wear.isFrom(ClothLayer::TOP)) {
            fit = {.m_least = 0.0035f, .m_leastAtWaist = 0.0125f};
        }
        const bool isUnderTop = std::ranges::any_of(others, [](const OutfitPiece& over) {
            return over.m_wear.m_parts.shares({BodyPart::CHEST, BodyPart::WAIST});
        });
        if (piece.m_wear.isIn(ClothLayer::BOTTOM) && isUnderTop) {
            fit.m_mostAtWaist = 0.0065f;
        }
        if (piece.m_isDesigned) {
            fit.m_looseness = designOf(static_cast<Slot>(piece.m_place), recipe).m_looseness;
        }
        if (isHeldTogether(m_outfit, index) && !piece.m_wear.isFrom(ClothLayer::OUTER)) {
            fit.m_looseness = std::min(fit.m_looseness, LOOSEST_TOP_INSIDE);
        }
        return fit;
    }

    /// A garment that others are tucked into, on the bare body.
    struct Tucking {
        SurfaceShape m_shape{};
        std::vector<ClothLayers::Footing> m_footings{};
        TuckRoom m_room;
    };

    /// The pieces of the outfit that others are tucked into; nothing in place of all others.
    [[nodiscard]] std::vector<std::optional<Tucking>> tuckings(const CharacterRecipe& recipe) const {
        std::vector<std::optional<Tucking>> tuckings(m_outfit.size());
        for (std::size_t index = 0; index < m_outfit.size(); ++index) {
            if (!m_outfit[index].m_wear.m_tucksIn) {
                continue;
            }
            const Garment& garment = garmentOf(m_outfit[index]);
            GarmentFit fit = fitOf(index, recipe);
            fit.m_least = TUCKING_ROOM;
            SurfaceShape shape = garment.shape(m_body, fit);
            std::vector<ClothLayers::Footing> footings;
            if (garment.isFootwear()) {
                for (std::size_t point = 0; point < shape.m_positions.size(); ++point) {
                    footings.push_back(m_skinLayer.footing(shape.m_positions[point], shape.m_normals[point]));
                }
            } else {
                footings = m_skinLayer.clear(shape, garment.outward(shape), garment.surface().corners(), TUCKING_ROOM);
            }
            TuckRoom room(m_body.m_surface, m_skinRings, footings);
            tuckings[index].emplace(std::move(shape), std::move(footings), std::move(room));
        }
        return tuckings;
    }

    /// Tucks `shape`, the piece `index` of the outfit over the skin `below`, into what is worn over it, and takes how
    /// far that draws each point in from its `gaps`. Returns which points something over them holds; empty for none.
    [[nodiscard]] std::vector<bool> tuckIn(
        std::size_t index,
        SurfaceShape& shape,
        std::span<float> gaps,
        std::span<const std::size_t> below,
        std::span<const std::optional<Tucking>> tuckings) const {
        const Garment& garment = garmentOf(m_outfit[index]);
        std::vector<bool> isHeld;
        if (isHeldTogether(m_outfit, index)) {
            isHeld.assign(shape.m_positions.size(), true);
        }
        for (std::size_t over = index + 1; over < m_outfit.size(); ++over) {
            constexpr BodyParts TRUNK{BodyPart::CHEST, BodyPart::WAIST, BodyPart::HIPS};
            const bool reaches = !garment.hangsOverLegs() || m_outfit[over].m_wear.m_parts.shares(TRUNK);
            if (!tuckings[over].has_value() || !reaches || garment.isFootwear()) {
                continue;
            }
            const std::vector<Vec3> before = shape.m_positions;
            tuckings[over]->m_room.tuck(shape, garment.surface().corners(), below);
            isHeld.resize(before.size(), false);
            for (std::size_t point = 0; point < before.size(); ++point) {
                const float drawnIn = length(shape.m_positions[point] - before[point]);
                gaps[point] = std::max(gaps[point] - drawnIn, 0.0f);
                isHeld[point] = isHeld[point] || drawnIn > 0.0f;
            }
        }
        return isHeld;
    }

    bool dress(const CharacterRecipe& recipe) {
        m_outfit = outfit(recipe);
        for (std::size_t place = 0; place < PLACES; ++place) {
            if (std::ranges::find(m_outfit, place, &OutfitPiece::m_place) == m_outfit.end()) {
                clearPiece(m_clothes[place]);
                m_shownCloth[place].clear();
                m_soft->wear(place, {});
            }
        }
        std::vector<bool> covered(m_space.surface().surfaceSize());
        std::vector<bool> leftOut = covered;
        m_worn.clear();
        standOn(m_body.m_surface);
        m_skinLayer = {};
        m_skinLayer.add(m_body.m_surface);
        m_wristLayers.reset();
        m_layers = m_skinLayer;
        m_outerwear.clear();
        m_allLayers.reset();
        /// The layers with the outerwear, once something lies over that.
        std::optional<ClothLayers> beyond;
        std::vector<ClothLimb> thighs = thighsOf(m_layers);
        m_sleeves = pushedSleeves(recipe, m_layers);
        const OutfitCover cover = coverOf();
        const std::vector<std::optional<Tucking>> tuckings = this->tuckings(recipe);
        std::vector<Dressed> footwear;
        /// The skin below each point of the layers.
        std::vector<std::size_t> skinBelow(m_body.m_surface.m_positions.size());
        std::iota(skinBelow.begin(), skinBelow.end(), std::size_t{0});
        std::size_t ground = skinBelow.size();
        for (std::size_t index = 0; index < m_outfit.size(); ++index) {
            const OutfitPiece& piece = m_outfit[index];
            keepGarment(piece.m_files);
            Wardrobe& worn = m_wardrobe[piece.m_files];
            if (!prepareCloth(piece, worn)) {
                return false;
            }
            const Garment& garment = *worn.m_garment;
            const RefinedSurface& surface = garment.surface();
            if (piece.is(Slot::TEETH)) {
                const std::vector<float> none(surface.surfaceSize());
                if (!placeCloth(piece, {.m_shape = garment.shape(m_body, {}), .m_gaps = none, .m_behind = none})) {
                    return false;
                }
                continue;
            }
            const bool isFootwear = garment.isFootwear();
            const float clearance = piece.m_wear.m_clearance;
            SurfaceShape shape;
            std::vector<ClothLayers::Footing> footings;
            if (tuckings[index].has_value()) {
                shape = tuckings[index]->m_shape;
                footings = tuckings[index]->m_footings;
            } else {
                shape = garment.shape(m_body, fitOf(index, recipe));
                if (isPushed(piece)) {
                    pushSleeves(shape, garment);
                }
                footings = isFootwear ? std::vector<ClothLayers::Footing>(shape.m_positions.size())
                                      : (beyond.has_value() ? *beyond : m_layers)
                                            .clear(shape, garment.outward(shape), surface.corners(), clearance);
            }
            std::vector<std::size_t> skin = skinBeneath(footings, skinBelow, surface.corners());
            std::vector<float> gaps(footings.size());
            std::ranges::transform(footings, gaps.begin(), [&](const ClothLayers::Footing& footing) {
                return std::max(footing.m_height - clearance, 0.0f);
            });
            std::vector<bool> isHeld = tuckIn(index, shape, gaps, skin, tuckings);
            std::ranges::for_each(gaps, [&](float& gap) { gap *= garment.inwardShare(); });
            surface.shade(shape);
            const bool isHeldAll = isHeldTogether(m_outfit, index);
            std::vector<ClothLimb> hungOver;
            if (garment.hangsOverLegs() && !isHeldAll) {
                for (ClothLimb& thigh : thighs) {
                    thigh.m_fromRadius += THIGH_CLEARANCE;
                    thigh.m_toRadius += THIGH_CLEARANCE;
                }
                hungOver = thighs;
            }
            const FabricLook& cloth = piece.m_isDesigned
                                          ? fabricLook(designOf(static_cast<Slot>(piece.m_place), recipe).m_fabric)
                                          : piece.m_cloth;
            ClothMotion motion = swayOf(garment, shape, gaps, hungOver, cloth.m_feel);
            const bool endsAtHips = !hungOver.empty() && isShort(shape, hungOver.front());
            m_soft->wear(
                piece.m_place,
                {.m_motion = std::move(motion), .m_thighs = std::move(hungOver), .m_endsAtHips = endsAtHips});
            std::vector<bool> covers(covered.size());
            for (std::size_t vertex = 0; vertex < covered.size(); ++vertex) {
                covers[vertex] = garment.covers(vertex) && !(isPushed(piece) && isBare(vertex));
                covered[vertex] = covered[vertex] || covers[vertex];
            }
            m_skinRings.shrink(covers, piece.m_wear.m_openRings);
            for (std::size_t vertex = 0; vertex < covers.size(); ++vertex) {
                leftOut[vertex] = leftOut[vertex] || covers[vertex];
            }
            const std::vector<float> none(footings.size());
            Dressed dressed{
                .m_piece = &piece,
                .m_garment = &garment,
                .m_fitted =
                    {.m_shape = std::move(shape),
                     .m_gaps = isFootwear ? none : std::move(gaps),
                     .m_isHeld = std::move(isHeld),
                     .m_behind = none,
                     .m_isLeftOut = std::vector<bool>(footings.size(), false)},
                .m_skin = std::move(skin)};
            const SurfaceShape& lying = dressed.m_fitted.m_shape;
            const bool isLast = index + 1 == m_outfit.size();
            const bool isGround = !piece.m_wear.isFrom(ClothLayer::OUTER);
            const SurfaceShape firm = isFootwear ? withoutLoosePieces(garment, lying) : SurfaceShape{};
            if (!isGround) {
                m_outerwear.push_back(lying);
            }
            if (isGround || !isLast) {
                const SurfaceShape& layer = isFootwear ? firm : lying;
                if (!isGround && !beyond.has_value()) {
                    beyond = m_layers;
                }
                (beyond.has_value() ? *beyond : m_layers).add(layer);
                if (isFootwear) {
                    skinBelow.insert(skinBelow.end(), layer.m_positions.size(), NO_SKIN);
                } else {
                    skinBelow.insert(skinBelow.end(), dressed.m_skin.begin(), dressed.m_skin.end());
                }
                ground = isGround ? skinBelow.size() : ground;
            }
            if (isFootwear) {
                standOn(lying);
                footwear.push_back(std::move(dressed));
                continue;
            }
            if (piece.m_wear.m_parts.has(BodyPart::HANDS) && !piece.m_wear.isFrom(ClothLayer::TOP)) {
                m_wristLayers = m_wristLayers.has_value() ? std::move(m_wristLayers) : m_skinLayer;
                m_wristLayers->add(lying);
            }
            m_worn.push_back(
                {.m_positions = lying.m_positions,
                 .m_influences = surface.influences(),
                 .m_firmness = piece.m_wear.isFrom(ClothLayer::TOP) ? TOP_FIRMNESS : 1.0f});
            constexpr BodyParts LEGS{BodyPart::HIPS, BodyPart::THIGHS, BodyPart::SHINS};
            if (piece.m_wear.m_parts.shares(LEGS) && !piece.m_wear.isFrom(ClothLayer::TOP)) {
                for (Dressed& shoes : footwear) {
                    tuckShoes(shoes, lying);
                }
            }
            if (piece.m_wear.m_parts.has(BodyPart::THIGHS) && !garment.hangsOverLegs()) {
                thighs = thighsOf(beyond.has_value() ? *beyond : m_layers);
            }
            if (!isLast) {
                const std::vector<float> behind = cover.behind(index + 1, piece.m_wear.m_layer);
                const std::vector<bool> hidden = cover.hidden(index + 1);
                for (std::size_t point = 0; point < dressed.m_skin.size(); ++point) {
                    if (dressed.m_skin[point] != NO_SKIN) {
                        dressed.m_fitted.m_behind[point] = behind[dressed.m_skin[point]];
                        dressed.m_fitted.m_isLeftOut[point] = hidden[dressed.m_skin[point]];
                    }
                }
            }
            if (!place(std::move(dressed))) {
                return false;
            }
        }
        dropGarments(m_outfit.size());
        const auto outer = std::ranges::find_if(
            m_outfit, [](const OutfitPiece& piece) { return piece.m_wear.isFrom(ClothLayer::OUTER); });
        const std::vector<float> underOuter =
            cover.behind(static_cast<std::size_t>(outer - m_outfit.begin()), static_cast<int>(ClothLayer::TOP));
        m_layersBehind.clear();
        for (std::size_t point = 0; point < ground; ++point) {
            const float behind = skinBelow[point] == NO_SKIN ? 0.0f : underOuter[skinBelow[point]];
            const bool isCloth = point >= m_body.m_surface.m_positions.size();
            m_layersBehind.push_back(isCloth && behind == 0.0f ? ON_CLOTHES : behind);
        }
        m_soft->dress(m_body, covered, m_worn);
        m_skinLeftOut = std::move(leftOut);
        m_skinBehind = cover.skinBehind();
        const bool isPlaced = std::ranges::all_of(footwear, [&](Dressed& shoes) { return place(std::move(shoes)); });
        return isPlaced && tuckSkin() && leaveOutSkin();
    }

    /// Shows `dressed` without the triangles that others hide.
    bool place(Dressed dressed) {
        const std::size_t place = dressed.m_piece->m_place;
        return placeCloth(*dressed.m_piece, std::move(dressed.m_fitted)) &&
               leaveOut(m_clothes[place], dressed.m_garment->surface(), m_fitted[place].m_isLeftOut);
    }

    /// Shows the garment `piece` as `fitted`.
    bool placeCloth(const OutfitPiece& piece, FittedCloth fitted) {
        const Wardrobe& worn = m_wardrobe.at(piece.m_files);
        const std::vector<std::byte> vertices = clothVertices(*worn.m_garment, fitted);
        Piece& shown = m_clothes[piece.m_place];
        m_fitted[piece.m_place] = std::move(fitted);
        if (m_shownCloth[piece.m_place] == piece.m_files && shown.m_mesh != nullptr) {
            return shown.m_mesh->writeVertices(vertices) && wearSkin(shown);
        }
        if (!placePiece(
                shown,
                GpuMesh::create(
                    m_renderer,
                    piece.m_files,
                    clothLayout(),
                    vertices,
                    worn.m_garment->surface().levels(),
                    castingParts(worn.m_look)),
                Render::Skin{m_bodySkin, m_joints},
                {})) {
            return false;
        }
        m_shownCloth[piece.m_place] = piece.m_files;
        return true;
    }

    /// The points of `garment` in `shape` that cloth can rest on.
    [[nodiscard]] static SurfaceShape withoutLoosePieces(const Garment& garment, const SurfaceShape& shape) {
        SurfaceShape firm;
        for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
            if (garment.loosePieces()[vertex] == 0) {
                firm.m_positions.push_back(shape.m_positions[vertex]);
                firm.m_normals.push_back(shape.m_normals[vertex]);
            }
        }
        return firm;
    }

    /// Tells what of `shoes` lies under `trousers`. A loose piece that they touch is tucked away as a whole.
    void tuckShoes(Dressed& shoes, const SurfaceShape& trousers) const {
        const Hems hems(trousers.m_positions, {m_body.m_joints[m_footJoints[0]], m_body.m_joints[m_footJoints[1]]});
        const std::span<const std::uint8_t> pieces = shoes.m_garment->loosePieces();
        FittedCloth& fitted = shoes.m_fitted;
        std::array<bool, std::numeric_limits<std::uint8_t>::max() + 1> isTucked{};
        for (std::size_t vertex = 0; vertex < pieces.size(); ++vertex) {
            const Vec3& point = fitted.m_shape.m_positions[vertex];
            fitted.m_behind[vertex] = std::max(fitted.m_behind[vertex], hems.cover(point, COVER_REACH));
            isTucked[pieces[vertex]] = isTucked[pieces[vertex]] || hems.hides(point);
        }
        isTucked[0] = false;
        for (std::size_t vertex = 0; vertex < pieces.size(); ++vertex) {
            fitted.m_isLeftOut[vertex] = fitted.m_isLeftOut[vertex] || isTucked[pieces[vertex]];
        }
    }

    /// The point of the skin under each point of the cloth with the triangles `corners` that lies over `footings`,
    /// points of layers that lie over the skin `skinBelow` themselves. Points that hang free have that of the cloth
    /// next to them; `NO_SKIN` where there is none.
    [[nodiscard]] static std::vector<std::size_t> skinBeneath(
        std::span<const ClothLayers::Footing> footings,
        std::span<const std::size_t> skinBelow,
        std::span<const std::uint32_t> corners) {
        std::vector<std::size_t> skin(footings.size());
        std::ranges::transform(footings, skin.begin(), [&](const ClothLayers::Footing& footing) {
            return footing.m_point.has_value() ? skinBelow[*footing.m_point] : NO_SKIN;
        });
        for (bool isSpreading = true; isSpreading;) {
            isSpreading = false;
            for (std::size_t corner = 0; corner < corners.size(); ++corner) {
                std::size_t& own = skin[corners[corner]];
                const std::size_t next = skin[corners[corner % 3 == 2 ? corner - 2 : corner + 1]];
                if (own == NO_SKIN && next != NO_SKIN) {
                    own = next;
                    isSpreading = true;
                }
            }
        }
        return skin;
    }

    /// Draws the skin under the clothes in and stills its muscles, so it does not show through them where they lie
    /// close.
    bool tuckSkin() {
        const std::vector<float> depths = m_skinRings.depths(m_under, TUCK_RINGS);
        const std::span<const std::uint32_t> sources = m_space.surface().sources();
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const Vec3 skin = m_body.m_surface.m_positions[sources[at]];
            const Vec3 normal = m_body.m_surface.m_normals[sources[at]];
            m_bodyVertices[at].m_position = skin - normal * (TUCK * depths[sources[at]]);
            m_bodyVertices[at].m_muscle[0] = m_renderMuscles[at];
            m_bodyVertices[at].m_muscle[1] = share(m_skinBehind[sources[at]]);
        }
        return m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices)));
    }

    /// `triangles` without those between `hidden` vertices of `surface`.
    [[nodiscard]] static std::vector<std::uint32_t>
    shownOf(std::span<const std::uint32_t> triangles, const RefinedSurface& surface, const std::vector<bool>& hidden) {
        std::vector<std::uint32_t> shown;
        shown.reserve(triangles.size());
        for (std::size_t corner = 0; corner < triangles.size(); corner += 3) {
            const std::span<const std::uint32_t> triangle = triangles.subspan(corner, 3);
            if (!std::ranges::all_of(triangle, [&](std::uint32_t at) { return hidden[surface.sources()[at]]; })) {
                shown.insert(shown.end(), triangle.begin(), triangle.end());
            }
        }
        return shown;
    }

    /// The triangles of the skin, those of each level of detail by `SkinPart`.
    [[nodiscard]] std::vector<std::vector<std::uint32_t>> skinSections() const {
        std::vector<std::vector<std::uint32_t>> sections;
        for (const std::vector<std::uint32_t>& level : m_space.surface().levels()) {
            const std::size_t first = sections.size();
            sections.resize(first + SKIN_PARTS);
            for (std::size_t corner = 0; corner < level.size(); corner += 3) {
                const std::span<const std::uint32_t> triangle = std::span(level).subspan(corner, 3);
                std::vector<std::uint32_t>& section = sections[first + m_isHead[triangle.front()]];
                section.insert(section.end(), triangle.begin(), triangle.end());
            }
        }
        return sections;
    }

    /// Draws the skin without what clothes hide of it.
    bool leaveOutSkin() {
        const std::vector<std::vector<std::uint32_t>> sections = skinSections();
        bool written = true;
        for (std::size_t index = 0; index < sections.size(); ++index) {
            const std::vector<std::uint32_t> shown = shownOf(sections[index], m_space.surface(), m_skinLeftOut);
            written = m_bodyPiece.m_mesh->writeIndices(index / SKIN_PARTS, shown, index % SKIN_PARTS) && written;
        }
        return written;
    }

    /// Draws `piece` without the triangles of `surface` that lie between `hidden` vertices.
    static bool leaveOut(Piece& piece, const RefinedSurface& surface, const std::vector<bool>& hidden) {
        const std::vector<std::vector<std::uint32_t>> levels = surface.levels();
        bool written = true;
        for (std::size_t level = 0; level < levels.size(); ++level) {
            written = piece.m_mesh->writeIndices(level, shownOf(levels[level], surface, hidden)) && written;
        }
        return written;
    }

    /// Moves `piece` with the body's current skin.
    bool wearSkin(Piece& piece) {
        return piece.m_entity.isNull() || m_scene.setComponent(piece.m_entity, Render::Skin{m_bodySkin, m_joints});
    }

    bool shapeBody(const CharacterRecipe& recipe) {
        m_body = m_space.shape(recipe, coversChest(outfit(recipe)));
        m_soft->shape(m_body, recipe.m_muscle);
        const Render::SkinHandle before = m_bodySkin;
        m_bodySkin = addSkin(m_body.m_joints);
        if (m_bodySkin.isNull()) {
            return false;
        }
        const RefinedSurface& surface = m_space.surface();
        const std::vector<Vec4> tangents = surface.tangents(m_body.m_surface);
        m_bodyVertices.resize(surface.sources().size());
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const std::uint32_t source = surface.sources()[at];
            m_bodyVertices[at] = vertexOf(surface, m_body.m_surface, tangents[at], at, source);
            std::copy_n(
                m_muscleFollows.begin() + static_cast<std::ptrdiff_t>(at * FOLLOWS),
                FOLLOWS,
                m_bodyVertices[at].m_follow.begin());
            for (std::size_t way = 0; way < WAYS; ++way) {
                m_bodyVertices[at].m_muscle[2 + way] =
                    static_cast<std::uint8_t>(int{m_muscleWays[at * WAYS + way]} + WAY_MIDDLE);
            }
        }
        shadeBody();
        if (m_bodyPiece.m_mesh == nullptr) {
            std::vector<GpuMesh::Part> parts;
            for (std::uint32_t part = 0; part < SKIN_PARTS; ++part) {
                for (GpuMesh::Part casting : castingParts(m_skinLooks[part])) {
                    casting.m_section = part;
                    parts.push_back(casting);
                }
            }
            if (!placePiece(
                    m_bodyPiece,
                    GpuMesh::create(
                        m_renderer,
                        "body",
                        skinLayout(),
                        std::as_bytes(std::span(m_bodyVertices)),
                        skinSections(),
                        parts,
                        1,
                        SKIN_PARTS),
                    Render::Skin{m_bodySkin, m_joints},
                    {})) {
                return false;
            }
        } else if (
            !m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices))) || !wearSkin(m_bodyPiece)) {
            return false;
        }
        const bool eyesPlaced = shapeEyes();
        for (Growth& growth : m_short) {
            if (!wearSkin(growth.m_piece)) {
                return false;
            }
        }
        if (!wearSkin(m_scalp.m_piece) || !wearSkin(m_fringe.m_piece)) {
            return false;
        }
        for (Piece& piece : m_clothes) {
            if (!wearSkin(piece)) {
                return false;
            }
        }
        if (!wearSkin(m_solids.m_piece) || !wearSkin(m_glasses.m_piece)) {
            return false;
        }
        if (!before.isNull()) {
            m_renderer.removeSkin(before);
        }
        return eyesPlaced;
    }

    bool shapeEyes() {
        const EyeMesh eyes = buildEyes(
            m_body.m_eyes,
            {static_cast<std::uint8_t>(m_eyeJoints[0]), static_cast<std::uint8_t>(m_eyeJoints[1])},
            static_cast<std::uint8_t>(m_soft->joints().m_head));
        const std::span<const std::byte> vertices = std::as_bytes(std::span(eyes.m_vertices));
        if (m_eyePiece.m_mesh != nullptr) {
            return m_eyePiece.m_mesh->writeVertices(vertices) && wearSkin(m_eyePiece);
        }
        const std::array parts{GpuMesh::Part{.m_material = m_eyeLook.m_handle}};
        return placePiece(
            m_eyePiece,
            GpuMesh::create(m_renderer, "eyes", eyeLayout(), vertices, std::array{eyes.m_indices}, parts),
            Render::Skin{m_bodySkin, m_joints},
            {});
    }

    /// Works out how much light the hair worn lets through to the skin. It goes along with the head to other bodies.
    void measureHairShade() {
        m_lightThroughHair.assign(m_space.surface().surfaceSize(), 1.0f);
        const float around = m_body.m_eyes[0].m_centre.y - 0.25f * m_scale;
        for (std::size_t vertex = 0; vertex < m_lightThroughHair.size(); ++vertex) {
            const Vec3 point = m_body.m_surface.m_positions[vertex];
            if (point.y > around) {
                m_lightThroughHair[vertex] = 0.25f + 0.75f * m_shade.seen(point, m_body.m_surface.m_normals[vertex]);
            }
        }
    }

    /// Fills in what the skin's vertices carry besides their shape, with the shade of the hair over them.
    void shadeBody() {
        const RefinedSurface& surface = m_space.surface();
        std::vector<std::uint8_t> occlusion(m_space.occlusion().begin(), m_space.occlusion().end());
        std::ranges::transform(
            m_space.occlusion(), m_lightThroughHair, occlusion.begin(), [](std::uint8_t light, float share) {
                return static_cast<std::uint8_t>(static_cast<float>(light) * share);
            });
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const std::uint32_t source = surface.sources()[at];
            m_bodyVertices[at].m_complexion = {
                occlusion[source], m_space.thinness()[source], m_space.curvature()[source], 0};
        }
    }

    [[nodiscard]] float tall() const {
        return m_body.m_height / TEMPLATE_HEIGHT;
    }

    /// The middle of the skull at rest.
    [[nodiscard]] Vec3 headMiddle() const {
        const Vec3 eye = m_body.m_eyes[0].m_centre;
        return {0.0f, eye.y + 0.02f * m_scale, eye.z - 0.10f * m_scale};
    }

    /// Fits the space around the head, and with it the hair and what it rests on, to the body and its clothes.
    void fitHead(const CharacterRecipe& recipe) {
        m_headSpace->fit(m_body, m_scale, standsOffShoulders(recipe));
    }

    /// The hair of the head as `recipe` wears it, with at most the share `detail` of the points its style asks for.
    [[nodiscard]] WornHair combed(const CharacterRecipe& recipe, float detail) const {
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        return style != m_hairdos.end()
                   ? style->second->wear(*m_headSpace, m_follicles->roots(HairGroup::SCALP, m_body), recipe, detail)
                   : WornHair{};
    }

    /// `hair`, combed for `recipe`, laid flat under what is worn on it.
    [[nodiscard]] CoveredHair covered(const CharacterRecipe& recipe, WornHair hair) const {
        CoveredHair result{.m_hair = std::move(hair)};
        press(result.m_hair, recipe, false, ground(nullptr));
        if (result.m_hair.m_strands.count() > 0) {
            result.m_cover = HairCover(result.m_hair.m_strands, headMiddle());
            press(result.m_hair, recipe, true, ground(&*result.m_cover));
        }
        return result;
    }

    /// What accessories lie on: the clothes and `cover`.
    [[nodiscard]] AccessoryGround ground(const HairCover* cover) const {
        return {.m_layers = &m_layers, .m_behind = m_layersBehind, .m_hair = cover, .m_headMiddle = headMiddle()};
    }

    /// What accessories lie on that go over the outerwear too.
    [[nodiscard]] AccessoryGround groundOverOuterwear(const HairCover* cover) {
        if (m_outerwear.empty()) {
            return ground(cover);
        }
        if (!m_allLayers.has_value()) {
            m_allLayers = m_layers;
            m_allLayersBehind = m_layersBehind;
            for (const SurfaceShape& shape : m_outerwear) {
                m_allLayers->add(shape);
                m_allLayersBehind.resize(m_allLayersBehind.size() + shape.m_positions.size(), ON_CLOTHES);
            }
        }
        AccessoryGround result = ground(cover);
        result.m_layers = &*m_allLayers;
        result.m_behind = m_allLayersBehind;
        return result;
    }

    /// Lays `hair` flat under what `recipe` wears on it: what lies on the hair, or else what goes around the head.
    void press(WornHair& hair, const CharacterRecipe& recipe, bool isOverHair, const AccessoryGround& ground) const {
        std::vector<FittedAccessory> fitted;
        for (const WornAccessory& worn : pressing(recipe)) {
            const Accessory* const accessory = accessoryOf(worn);
            if (accessory->isOverHair() == isOverHair) {
                std::ranges::move(accessory->fit(worn, m_body, ground), std::back_inserter(fitted));
            }
        }
        std::vector<HairPress::Piece> pieces;
        std::ranges::transform(fitted, std::back_inserter(pieces), [](const FittedAccessory& one) {
            return HairPress::Piece{one.m_positions, one.m_model->m_levels.front()};
        });
        for (const OutfitPiece& piece : m_outfit) {
            if (isHeadwear(piece) && !isOverHair) {
                pieces.push_back({m_fitted[piece.m_place].m_shape.m_positions, garmentOf(piece).surface().corners()});
            }
        }
        if (pieces.empty()) {
            return;
        }
        const HairPress press(pieces, headMiddle());
        std::vector<Vec3> head;
        std::ranges::copy_if(m_body.m_surface.m_positions, std::back_inserter(head), [&](const Vec3& place) {
            return place.y > headMiddle().y - HEAD_BELOW * m_scale;
        });
        const ScalpDistance skin(*m_headSpace, head, headMiddle());
        for (Strands* const strands : {&hair.m_strands, &hair.m_fringe}) {
            for (std::size_t strand = 0; strand < strands->count(); ++strand) {
                press.press(strands->strand(strand), skin);
            }
        }
        GuideHairs& guides = hair.m_guides;
        guides.m_held.resize(guides.m_points.size(), false);
        for (std::size_t at = 0; at < guides.m_points.size(); at += guides.m_perGuide) {
            press.press(std::span(guides.m_points).subspan(at, guides.m_perGuide), skin);
        }
        for (std::size_t at = 0; at < guides.m_points.size(); ++at) {
            guides.m_held[at] = guides.m_held[at] || press.covers(guides.m_points[at]);
        }
    }

    [[nodiscard]] static bool isHeadwear(const OutfitPiece& piece) {
        return piece.m_wear.m_parts.has(BodyPart::HEAD);
    }

    /// The files of the garments of `outfit` that lie on the hair of the head.
    [[nodiscard]] static std::vector<std::string> headwearOf(const std::vector<OutfitPiece>& outfit) {
        std::vector<std::string> files;
        for (const OutfitPiece& piece : outfit) {
            if (isHeadwear(piece)) {
                files.push_back(piece.m_files);
            }
        }
        return files;
    }

    /// What `worn` is made from; `nullptr` when that has not arrived.
    [[nodiscard]] const Accessory* accessoryOf(const WornAccessory& worn) const {
        const auto found = m_accessories.find(worn.m_kind);
        return found != m_accessories.end() ? found->second.get() : nullptr;
    }

    /// Where what `recipe` wears on its head presses the hair flat, regardless of its colours.
    [[nodiscard]] std::vector<WornAccessory> pressing(const CharacterRecipe& recipe) const {
        std::vector<WornAccessory> worn = wornTogether(recipe.m_accessories);
        std::erase_if(worn, [&](const WornAccessory& one) {
            const Accessory* const accessory = accessoryOf(one);
            return accessory == nullptr || !accessory->pressesHair();
        });
        return withoutLooks(std::move(worn));
    }

    /// Where `recipe` wears something on its wrists.
    [[nodiscard]] static std::vector<WornAccessory> onWrists(const CharacterRecipe& recipe) {
        std::vector<WornAccessory> worn = wornTogether(recipe.m_accessories);
        std::erase_if(worn, [](const WornAccessory& one) { return !isOnWrist(one.m_kind); });
        return withoutLooks(std::move(worn));
    }

    /// `worn` with nothing but what says where each piece is and how large.
    [[nodiscard]] static std::vector<WornAccessory> withoutLooks(std::vector<WornAccessory> worn) {
        for (WornAccessory& one : worn) {
            one = {
                .m_kind = one.m_kind,
                .m_side = one.m_side,
                .m_up = one.m_up,
                .m_along = one.m_along,
                .m_size = one.m_size};
        }
        return worn;
    }

    /// The sleeves of `recipe` that make room for what it wears on its wrists; `layers` hold the skin.
    [[nodiscard]] std::vector<PushedSleeve> pushedSleeves(const CharacterRecipe& recipe, const ClothLayers& layers)
        const {
        std::vector<PushedSleeve> sleeves;
        for (const WornAccessory& worn : onWrists(recipe)) {
            const Accessory* const accessory = accessoryOf(worn);
            if (accessory == nullptr) {
                continue;
            }
            for (const FittedAccessory& fitted : accessory->fit(worn, m_body, {})) {
                const ForearmJoints& joints = m_forearmJoints[fitted.m_positions.front().x > 0.0f ? 0 : 1];
                const Vec3 elbow = m_body.m_joints[joints.m_elbow];
                const Vec3 wrist = m_body.m_joints[joints.m_wrist];
                const Vec3 way = normalize(wrist - elbow);
                float start = length(wrist - elbow);
                for (const Vec3& place : fitted.m_positions) {
                    start = std::min(start, dot(place - elbow, way));
                }
                sleeves.emplace_back(layers.limb(elbow, wrist), start - ABOVE_WRISTBAND);
            }
        }
        return sleeves;
    }

    bool addAccessoryFile(std::string_view name, std::vector<std::byte> bytes) {
        const std::string_view file = name.substr(ACCESSORY_DIRECTORY.size());
        for (std::uint32_t index = 1; index < static_cast<std::uint32_t>(AccessoryKind::COUNT); ++index) {
            const auto kind = static_cast<AccessoryKind>(index);
            if (file == std::string(accessoryFile(kind)) + std::string(SHAPE_ENDING)) {
                const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
                std::unique_ptr<Accessory> accessory =
                    arrays != nullptr
                        ? Accessory::create(*arrays, m_space.surface().surfaceSize(), m_space.jointCount())
                        : nullptr;
                const bool read = accessory != nullptr;
                m_accessories[kind] = std::move(accessory);
                return read;
            }
        }
        return false;
    }

    /// Puts the accessories of `recipe` on the body as it is dressed and combed now.
    bool adorn(const CharacterRecipe& recipe) {
        const std::vector<WornAccessory> worn = wornTogether(recipe.m_accessories);
        const HairCover* const hair = m_cover.has_value() ? &*m_cover : nullptr;
        const AccessoryGround outside = ground(hair);
        const bool isAnyOver = std::ranges::any_of(worn, isOverOuterwear, &WornAccessory::m_kind);
        const AccessoryGround overAll = isAnyOver ? groundOverOuterwear(hair) : outside;
        const AccessoryGround wrists{.m_layers = m_wristLayers.has_value() ? &*m_wristLayers : &m_skinLayer};
        m_adorned.clear();
        for (const WornAccessory& one : worn) {
            const Accessory* const accessory = accessoryOf(one);
            if (accessory == nullptr) {
                continue;
            }
            const bool isWristband = isOnWrist(one.m_kind);
            for (FittedAccessory& fitted : accessory->fit(
                     one, m_body, isWristband ? wrists : (isOverOuterwear(one.m_kind) ? overAll : outside))) {
                if ((isWristband || isRing(one.m_kind)) && isMostlyOn(fitted, isWristband ? m_gauntleted : m_gloved)) {
                    continue;
                }
                m_adorned.push_back(std::move(fitted));
            }
        }
        return showAdornments();
    }

    /// Draws the accessories that are not set aside.
    bool showAdornments() {
        AccessoryMesh mesh;
        for (const FittedAccessory& fitted : m_adorned) {
            if (std::ranges::find(m_aside, sidedOf(fitted.m_worn)) == m_aside.end()) {
                mesh.add(fitted);
            }
        }
        const bool solid = placeAdornment(m_solids, mesh.m_solid, false);
        return placeAdornment(m_glasses, mesh.m_glass, true) && solid;
    }

    /// Whether `fitted` is on `skin` for the most part.
    [[nodiscard]] static bool isMostlyOn(const FittedAccessory& fitted, const std::vector<bool>& skin) {
        const std::vector<std::uint16_t>& anchors = fitted.m_model->m_anchors;
        const auto on = std::ranges::count_if(anchors, [&](std::uint16_t anchor) { return skin[anchor]; });
        return 2 * static_cast<std::size_t>(on) > anchors.size();
    }

    bool placeAdornment(Adornment& adornment, const AccessoryMesh::Surface& surface, bool isGlass) {
        if (surface.m_levels.front().empty()) {
            clearPiece(adornment.m_piece);
            return true;
        }
        const std::span<const std::byte> vertices = std::as_bytes(std::span(surface.m_vertices));
        GpuMesh* const mesh = adornment.m_piece.m_mesh.get();
        const auto fits = [&](std::size_t level) {
            return surface.m_levels[level].size() <= adornment.m_corners[level];
        };
        if (mesh != nullptr && adornment.m_vertices == surface.m_vertices.size() && fits(0) && fits(1)) {
            return mesh->writeVertices(vertices) && mesh->writeIndices(0, surface.m_levels[0]) &&
                   mesh->writeIndices(1, surface.m_levels[1]) && wearSkin(adornment.m_piece);
        }
        if (adornment.m_look.m_material == nullptr && !createAdornmentLook(adornment.m_look, isGlass)) {
            return false;
        }
        adornment.m_vertices = surface.m_vertices.size();
        adornment.m_corners = {surface.m_levels[0].size(), surface.m_levels[1].size()};
        const std::array casting = castingParts(adornment.m_look);
        return placePiece(
            adornment.m_piece,
            GpuMesh::create(
                m_renderer,
                "accessories",
                accessoryLayout(),
                vertices,
                surface.m_levels,
                std::span(casting).first(isGlass ? 1 : casting.size())),
            Render::Skin{m_bodySkin, m_joints},
            {});
    }

    bool createAdornmentLook(Look& look, bool isGlass) {
        const std::string_view family = m_quality.m_isLean ? "HumanAccessoryLean" : "HumanAccessory";
        const Render::MaterialOptions options{
            .m_alphaMode = isGlass ? Junk::Assets::AlphaMode::BLEND : Junk::Assets::AlphaMode::OPAQUE,
            .m_doubleSided = !isGlass,
            .m_use = Render::SurfaceUse::CAMERA};
        return createLook(look, family, {}, {}, options) && (isGlass || createShadowLook(look, true));
    }

    /// The share of its points that hair keeps on this device.
    [[nodiscard]] float pointShare() const {
        return m_detail.m_hair < ALL_POINTS_FROM ? FEWER_POINTS : 1.0f;
    }

    /// Works out how `hair`, combed for `recipe`, is shaded and drawn.
    [[nodiscard]] LaidHair laidOut(const CharacterRecipe& recipe, CoveredHair hair) const {
        LaidHair laid{.m_hair = std::move(hair.m_hair), .m_cover = std::move(hair.m_cover)};
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        if (style != m_hairdos.end()) {
            laid.m_hair.m_strands.m_width = style->second->styling().m_width * STRAND_WIDTH * std::sqrt(m_scale);
        }
        laid.m_shade = HairShade(laid.m_hair.m_strands);
        laid.m_strands = layOutScalp(laid.m_hair, laid.m_shade, headMiddle());
        laid.m_fringe = layOutShort(
            laid.m_hair.m_fringe, m_follicles->roots(HairGroup::SCALP, m_body), m_space.surface().influences(), {});
        return laid;
    }

    /// Puts `hair`, laid out for `recipe`, on the head.
    bool wearHair(const CharacterRecipe& recipe, LaidHair hair) {
        const Stopwatch watch;
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        const HairStyling styling =
            style == m_hairdos.end() ? HairStyling{.m_stiffness = 0.5f} : style->second->styling();
        m_scalp.m_width = hair.m_hair.m_strands.m_width;
        m_fringe.m_width = hair.m_hair.m_fringe.m_width;
        m_scalpRoughness = styling.m_roughness;
        m_shade = std::move(hair.m_shade);
        const Vec3 centre = headMiddle();
        m_wornAround = centre;
        m_cover = std::move(hair.m_cover);
        const float tip = recipe.m_hairStyle == HairStyle::BUZZ ? 0.8f : 0.30f;
        const bool placed = hang(hair.m_hair.m_guides, styling.m_stiffness) &&
                            placeGrowth(
                                m_scalp,
                                hair.m_strands,
                                {.m_root = SCALP_ROOT_WIDTH, .m_tip = tip},
                                static_cast<float>(m_soft->joints().m_head),
                                centre,
                                true) &&
                            placeGrowth(m_fringe, hair.m_fringe, {.m_root = 0.8f, .m_tip = 0.1f}, -1.0f, {}, false);
        colourHair(recipe);
        measureHairShade();
        shadeBody();
        const bool shaded = m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices)));
        m_timings.m_hair = watch.milliseconds();
        return placed && shaded;
    }

    /// Forgets the hair that is being combed.
    void dropCombedHair() {
        m_combed.reset();
        m_covered.reset();
        m_laid.reset();
    }

    /// Puts the hair worn on the head as it is now, until hair combed for that head replaces it.
    void carryHair() {
        const Vec3 centre = headMiddle();
        m_soft->carryHair(centre - m_wornAround, m_scale);
        for (Growth* growth : {&m_fringe, &m_short[BEARD]}) {
            growth->m_carried = growth->m_carried + centre - m_wornAround;
            for (Look* look : {&growth->m_look, &growth->m_caster}) {
                set(*look, "centre", Vec4::fromVec3(growth->m_carried, growth->m_rootWidth));
            }
        }
        m_wornAround = centre;
        for (Look* look : {&m_scalp.m_look, &m_scalp.m_caster}) {
            set(*look, "centre", Vec4::fromVec3(centre, SCALP_ROOT_WIDTH));
        }
    }

    /// Lets light at the teeth as far as the mouth is `open`, from 0 to 1.
    void lightTeeth(float open) {
        const float dark = MOUTH_DARKNESS * (1.0f - smoothstep(0.0f, MOUTH_LIT, open));
        const auto teeth =
            std::ranges::find_if(m_outfit, [](const OutfitPiece& piece) { return piece.is(Slot::TEETH); });
        if (dark == m_mouthDarkness || teeth == m_outfit.end()) {
            return;
        }
        m_mouthDarkness = dark;
        Wardrobe& worn = m_wardrobe[teeth->m_files];
        finish(worn, lookOf(*teeth, *worn.m_garment));
    }

    /// Hands how far the shoulders reach to the device, for the hair that lies on them.
    void showShoulders() {
        const std::span<const float> reaches = m_soft->shoulders().reaches();
        for (std::size_t at = 0; at < m_shoulderTexels.size(); ++at) {
            const std::size_t row = at / (ShoulderMap::AROUND + 1);
            const std::size_t column = at % (ShoulderMap::AROUND + 1) % ShoulderMap::AROUND;
            m_shoulderTexels[at] = {halfOf(reaches[row * ShoulderMap::AROUND + column]), 0, 0, 0};
        }
        m_shoulderReaches->write(m_shoulderTexels);
        const Vec3 centre = m_soft->shoulders().centre() + stands();
        for (Look* look : {&m_scalp.m_look, &m_scalp.m_caster, &m_short[BEARD].m_look, &m_short[BEARD].m_caster}) {
            set(*look, "chest", Vec4::fromVec3(centre, SoftMotion::OFF_THE_SHOULDERS));
            upload(*look);
        }
    }

    /// How firmly the hair around each of `points` keeps its place on the head: firmly where it lies on the skull, not
    /// at all where it hangs free.
    [[nodiscard]] std::vector<float> skullHolds(std::span<const Vec3> points) const {
        const float eyes = m_body.m_eyes[0].m_centre.y;
        std::vector<float> holds;
        holds.reserve(points.size());
        for (const Vec3& point : points) {
            const float height = (point.y - eyes) / m_scale;
            const float away = m_headSpace->at(point).m_distance / m_scale;
            holds.push_back(
                SKULL_HOLD * smoothstep(-0.075f, 0.010f, height) * (1.0f - smoothstep(0.022f, 0.055f, away)));
        }
        return holds;
    }

    /// Starts to swing the hair with `guides`; without guides it does not swing.
    bool hang(const GuideHairs& guides, float stiffness) {
        m_swingTexels.clear();
        if (guides.m_points.empty()) {
            m_soft->hang(std::nullopt);
            return true;
        }
        std::vector<float> gaps;
        for (const Vec3& point : guides.m_points) {
            gaps.push_back(std::min(HAIR_GAP, m_headSpace->at(point).m_distance));
        }
        std::vector<float> holds = skullHolds(guides.m_points);
        for (std::size_t at = 0; at < guides.m_held.size(); ++at) {
            holds[at] = guides.m_held[at] ? 1.0f : holds[at];
        }
        m_soft->hang(SoftMotion::Hair{
            .m_motion = HairMotion(guides.m_points, std::move(holds), std::move(gaps), guides.m_perGuide, stiffness),
            .m_head = m_headSpace,
            .m_scale = m_scale});
        const auto rows = static_cast<std::uint32_t>(guides.m_points.size() / guides.m_perGuide);
        const auto columns = static_cast<std::uint32_t>(m_soft->hair()->swingsPerGuide());
        m_swingTexels.resize(std::size_t{rows} * columns);
        if (m_swing == nullptr || m_swing->height() != rows || m_swing->width() != columns) {
            clearGrowth(m_scalp);
            m_swing = GpuTable::create(m_renderer.device(), "swing", columns, rows);
        }
        return m_swing != nullptr;
    }

    /// Hands how the hair swings to the device.
    void showSwing() {
        const HairMotion* const hair = m_soft->hair();
        if (hair == nullptr) {
            return;
        }
        const std::vector<Vec4> swings = hair->swings(m_soft->shoulders(), SoftMotion::OFF_THE_SHOULDERS);
        std::ranges::transform(swings, m_swingTexels.begin(), [](const Vec4& swing) {
            return HalfTexel{halfOf(swing.x), halfOf(swing.y), halfOf(swing.z), halfOf(swing.w)};
        });
        m_swing->write(m_swingTexels);
    }

    /// Puts the strands of `sheet` in the scene as `growth`. `joint` moves them all, or none when it is negative and
    /// each names its own; `casts` says whether they cast shadows.
    bool placeGrowth(
        Growth& growth,
        const StrandSheet& sheet,
        const StrandTaper& taper,
        float joint,
        const Vec3& centre,
        bool casts) {
        const bool blends = joint < 0.0f;
        if (sheet.m_count == 0) {
            clearGrowth(growth);
            return true;
        }
        const bool fits = growth.m_table != nullptr && growth.m_table->width() == sheet.m_width &&
                          growth.m_table->height() >= sheet.m_height && growth.m_points == sheet.m_points &&
                          growth.m_joints == sheet.m_joints;
        if (!fits && !createGrowth(growth, sheet, blends, casts)) {
            clearGrowth(growth);
            return false;
        }
        growth.m_rootWidth = taper.m_root;
        growth.m_carried = {};
        const bool swings = joint >= 0.0f && !m_swingTexels.empty();
        growth.m_swing = Vec4{
            swings ? static_cast<float>(m_swing->height()) : 0.0f,
            swings ? static_cast<float>(m_swing->width()) : 1.0f,
            taper.m_tip,
            joint >= 0.0f ? HAIRS_IN_STRAND : 1.0f};
        for (Look* look : {&growth.m_look, &growth.m_caster}) {
            set(*look,
                "table",
                Vec4{
                    static_cast<float>(sheet.m_columns),
                    static_cast<float>(sheet.m_points),
                    static_cast<float>(sheet.m_header),
                    joint});
            set(*look, "centre", Vec4::fromVec3(centre, taper.m_root));
            set(*look, "blending", Vec4{blends ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f});
            set(*look, "swing", growth.m_swing);
        }
        growth.m_piece.m_mesh->setRepeats(sheet.m_count / STRANDS_PER_REPEAT);
        return growth.m_table->write(sheet.m_texels);
    }

    bool createGrowth(Growth& growth, const StrandSheet& sheet, bool blends, bool casts) {
        clearGrowth(growth);
        growth.m_points = sheet.m_points;
        growth.m_joints = sheet.m_joints;
        growth.m_table = GpuTable::create(m_renderer.device(), "strands", sheet.m_width, sheet.m_height);
        if (growth.m_table == nullptr) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"strandTexture", growth.m_table->view()},
            Render::MaterialTexture{"swingTexture", (m_swing == nullptr ? growth.m_table : m_swing)->view()},
            Render::MaterialTexture{"shoulderTexture", m_shoulderReaches->view()}};
        const std::array samplers{Render::MaterialSampler{"swingSampler", m_clamping}};
        const Render::MaterialOptions hair{
            .m_alphaMode = blends ? Junk::Assets::AlphaMode::BLEND : Junk::Assets::AlphaMode::MASK,
            .m_doubleSided = true,
            .m_erasesAlpha = true};
        const Render::MaterialOptions caster{.m_doubleSided = true, .m_use = Render::SurfaceUse::SHADOWS};
        if (!createLook(growth.m_look, "HumanHair", textures, samplers, hair) ||
            (casts && !createLook(growth.m_caster, "HumanHairCaster", textures, samplers, caster))) {
            return false;
        }
        const std::uint32_t halves = (sheet.m_points - 1) * 2;
        std::vector<RibbonCorner> corners;
        std::array<std::vector<std::uint32_t>, RIBBON_LEVELS.size()> levels;
        for (std::uint32_t strand = 0; strand < STRANDS_PER_REPEAT; ++strand) {
            const auto first = static_cast<std::uint32_t>(corners.size());
            for (std::uint32_t half = 0; half <= halves; ++half) {
                const float place = static_cast<float>(half) * 0.5f;
                corners.push_back({place, -1.0f, static_cast<float>(strand)});
                corners.push_back({place, 1.0f, static_cast<float>(strand)});
            }
            for (std::size_t level = 0; level < levels.size(); ++level) {
                for (std::size_t piece = 1; piece < sheet.m_joints[level].size(); ++piece) {
                    const std::uint32_t from = first + sheet.m_joints[level][piece - 1] * 2;
                    const std::uint32_t to = first + sheet.m_joints[level][piece] * 2;
                    levels[level].insert(levels[level].end(), {from, from + 1, to, to, from + 1, to + 1});
                }
            }
        }
        std::vector<GpuMesh::Part> parts{{.m_material = growth.m_look.m_handle}};
        if (casts) {
            parts.push_back({.m_material = growth.m_caster.m_handle, .m_share = CASTER_SHARE, .m_isCoarse = true});
        }
        return placePiece(
            growth.m_piece,
            GpuMesh::create(
                m_renderer,
                "ribbons",
                ribbonLayout(),
                std::as_bytes(std::span(corners)),
                levels,
                parts,
                std::max(sheet.m_height * sheet.m_columns / STRANDS_PER_REPEAT, 2u)),
            Render::Skin{m_bodySkin, m_joints},
            {});
    }

    /// The hair of `group` that `recipe` grows out of `roots`.
    [[nodiscard]] Strands shortHair(HairGroup group, std::span<const HairRoot> roots, const CharacterRecipe& recipe)
        const {
        const float size = group == HairGroup::BODY ? tall() : m_scale;
        const HeadSpace* skin = group == HairGroup::BODY ? nullptr : m_headSpace.get();
        return growShortHair(group, roots, skin, recipe, size, m_under);
    }

    /// Grows the hair of `SHORT_GROUPS[index]` as `recipe` wears it.
    bool growShort(std::size_t index, const CharacterRecipe& recipe) {
        const bool isBeard = index == BEARD;
        const std::vector<HairRoot> roots = m_follicles->roots(SHORT_GROUPS[index], m_body);
        const Strands strands = shortHair(SHORT_GROUPS[index], roots, recipe);
        m_short[index].m_width = strands.m_width;
        const StrandTaper taper = isBeard && recipe.m_beardStyle == BeardStyle::STUBBLE
                                      ? StrandTaper{.m_root = 1.0f, .m_tip = 0.8f}
                                  : index == LASH ? StrandTaper{.m_root = 1.0f, .m_tip = 0.25f}
                                                  : StrandTaper{.m_root = 0.9f, .m_tip = 0.12f};
        const StrandSheet sheet =
            layOutShort(strands, roots, m_space.surface().influences(), isBeard ? HairShade(strands) : HairShade{});
        return placeGrowth(m_short[index], sheet, taper, -1.0f, {}, isBeard);
    }

    void colourHair(const CharacterRecipe& recipe) {
        const HairInks inks = hairInks(recipe);
        const Vec4 grey = Vec4::fromVec3(inks.m_grey, inks.m_greying);
        const float wider = widerFor(m_detail.m_hair);
        const float bundled = HAIR_BUNDLE * m_detail.m_hair / strandShare(m_detail);
        const auto paint = [&](Look& look,
                               const Vec3& root,
                               const Vec3& end,
                               float width,
                               float roughness,
                               float shine,
                               float bundle) {
            set(look, "root", Vec4::fromVec3(root, roughness));
            set(look, "tip", Vec4::fromVec3(end, shine));
            set(look, "grey", grey);
            set(look, "shape", Vec4{width, m_detail.m_pixelsPerMetre, 0.40f, bundle});
            upload(look);
        };
        const Vec4& swing = m_scalp.m_swing;
        set(m_scalp.m_look, "swing", Vec4{swing.x, swing.y, swing.z, swing.w * wider});
        paint(m_scalp.m_look, inks.m_root, inks.m_tip, m_scalp.m_width * wider, m_scalpRoughness, 0.42f, bundled);
        paint(
            m_scalp.m_caster,
            inks.m_body,
            inks.m_tip,
            m_scalp.m_width * wider,
            0.4f,
            1.0f,
            CASTER_WIDTH / (m_scalp.m_width * std::sqrt(wider)));
        paint(m_fringe.m_look, inks.m_root, inks.m_tip, m_fringe.m_width, 0.5f, 0.2f, 1.9f);
        const auto paintShort = [&](std::size_t index, const Vec3& ink, float roughness, float shine, float bundle) {
            paint(m_short[index].m_look, ink, ink, m_short[index].m_width, roughness, shine, bundle);
        };
        paintShort(0, inks.m_brow, 0.45f, 0.12f, 2.0f);
        paint(m_short[LASH].m_look, inks.m_lash, inks.m_lash, m_short[LASH].m_width, 0.45f, 0.05f, 2.4f);
        set(m_short[LASH].m_look, "grey", Vec4{});
        upload(m_short[LASH].m_look);
        paintShort(BEARD, inks.m_beard, 0.42f, 0.22f, 1.6f);
        paintShort(3, inks.m_body, 0.45f, 0.5f, BODY_HAIR_BUNDLE);
        paint(m_short[BEARD].m_caster, inks.m_beard, inks.m_beard, m_short[BEARD].m_width, 0.4f, 0.7f, 6.0f);
    }

    [[nodiscard]] Look& skinLookOf(SkinPart part) {
        return m_skinLooks[static_cast<std::size_t>(part)];
    }

    /// Keeps `picture`, whose file holds `bytes`.
    bool addSkinPicture(SkinPicture picture, std::span<const std::byte> bytes) {
        const auto index = static_cast<std::size_t>(picture);
        const std::string_view name = SKIN_PICTURES[index];
        const std::uint32_t highest = index < SkinMaps::FILES ? m_quality.m_skinTexels : ANY_HEIGHT;
        m_skinPictures[index] = shared(name, bytes, highest, kindOf(picture), levelsOf(picture));
        if (picture == SkinPicture::GRAIN) {
            const auto slopesOf = [&](const std::string& tile, bool isHead) {
                return m_textures->obtain(tile, [&]() -> std::unique_ptr<GpuTexture> {
                    const std::optional<ColourImage> heights = decodeImage(bytes);
                    return heights.has_value()
                               ? GpuTexture::create(
                                     m_renderer.device(), tile, grainSlopes(*heights, isHead), GpuTexture::Kind::VALUES)
                               : nullptr;
                });
            };
            m_grainSlopes = {slopesOf("bodyGrainSlopes", false), slopesOf("headGrainSlopes", true)};
            return m_grainSlopes[0] != nullptr && m_grainSlopes[1] != nullptr && m_skinPictures[index] != nullptr;
        }
        return m_skinPictures[index] != nullptr;
    }

    [[nodiscard]] SkinPictures skinPictures() const {
        SkinPictures views{};
        std::ranges::transform(
            m_skinPictures, views.begin(), [](const std::shared_ptr<GpuTexture>& picture) { return picture->view(); });
        views[static_cast<std::size_t>(SkinPicture::CRINKLES)] =
            m_grainSlopes[static_cast<std::size_t>(SkinPart::BODY)]->view();
        return views;
    }

    void colourSkin(const CharacterRecipe& recipe) {
        m_skinColours = skinLook(recipe, false);
        for (const SkinPart part : {SkinPart::BODY, SkinPart::HEAD}) {
            const SkinLook colours = skinLook(recipe, part == SkinPart::HEAD);
            Look& look = skinLookOf(part);
            set(look, "pigment", colours.m_pigment);
            set(look, "relief", colours.m_relief);
            set(look, "surface", colours.m_surface);
            upload(look);
        }
    }

    void colourEyes(const CharacterRecipe& recipe) {
        m_eyeColours = eyeLook(recipe);
        set(m_eyeLook, "iris", m_eyeColours.m_iris);
        upload(m_eyeLook);
    }

    /// How the lids lie over the eyes when they are `closed`, from 0 to 1, and the eyes look up by `pitch`.
    [[nodiscard]] Vec4 lidsAt(float closed, float pitch) const {
        const float upper = m_body.m_eyes[0].m_blinkAngle;
        return m_eyeColours.m_lids +
               Vec4{upper * (0.54f - closed) + pitch * 0.5f, -upper * 0.48f + pitch * 0.2f, 0.0f, 0.0f};
    }

    /// Paints the colours of the skin where `recipe` changes them or where there are `newMarks`, and has its relief
    /// painted by `paintSheet`.
    bool paintSkin(const CharacterRecipe& recipe, bool newMarks) {
        const Stopwatch watch;
        const std::optional<SkinPaints> before = std::exchange(m_painted, skinPaints(recipe));
        const SkinPaints& paints = *m_painted;
        const bool newVeins = !before.has_value() || before->m_veins != paints.m_veins;
        const auto isNew = [&](SkinPaint SkinPaints::*part) {
            return newMarks || !before.has_value() || !sameColours((*before).*part, paints.*part);
        };
        const bool newBody = isNew(&SkinPaints::m_body);
        const bool newHead = isNew(&SkinPaints::m_head);
        const auto paint = [&](SkinSheet sheet, std::span<const CanvasPrint> prints) {
            return m_skinSheets->paint(sheet, paints, skinPictures(), prints);
        };
        bool painted = !newVeins || paint(SkinSheet::VEINS, {});
        painted =
            (!newBody || paint(SkinSheet::BODY_COLOURS, marksOn(recipe, paints, skinPictures(), false))) && painted;
        painted =
            (!newHead || paint(SkinSheet::HEAD_COLOURS, marksOn(recipe, paints, skinPictures(), true))) && painted;
        const auto wait = [&](SkinSheet sheet, bool isNewer) {
            if (isNewer && std::ranges::find(m_sheetsLater, sheet) == m_sheetsLater.end()) {
                m_sheetsLater.push_back(sheet);
            }
        };
        wait(SkinSheet::HEAD_RELIEF, newHead || newVeins || before->m_head != paints.m_head);
        wait(SkinSheet::BODY_RELIEF, newBody || before->m_body != paints.m_body);
        while (!before.has_value() && !m_sheetsLater.empty()) {
            paintSheet();
        }
        m_timings.m_skin = watch.milliseconds();
        return painted;
    }

    /// Paints the first of the sheets that wait for it.
    void paintSheet() {
        if (m_sheetsLater.empty() || !m_painted.has_value()) {
            return;
        }
        const SkinSheet sheet = m_sheetsLater.front();
        m_sheetsLater.erase(m_sheetsLater.begin());
        if (!m_skinSheets->paint(sheet, *m_painted, skinPictures())) {
            JUNK_LOG_ERROR(TAG, "paintSkinFailed: reason=relief");
        }
    }

    /// What the skin of `recipe` is painted from, in textures of the sizes that the character's have.
    [[nodiscard]] SkinPaints skinPaints(const CharacterRecipe& recipe) const {
        return skinPaints(recipe, m_quality.m_skinTexels, m_quality.m_headTexels);
    }

    [[nodiscard]] SkinPaints
    skinPaints(const CharacterRecipe& recipe, std::uint32_t bodyTexels, std::uint32_t headTexels) const {
        const HairInks inks = hairInks(recipe);
        const Vec3 hair = (inks.m_body + (inks.m_grey - inks.m_body) * inks.m_greying) * ROOT_SHADE;
        return {
            .m_veins = m_veinNetwork->of(recipe),
            .m_body = paintFor(recipe, *m_skinDetails, *m_creases, hair, false, bodyTexels),
            .m_head = paintFor(recipe, *m_skinDetails, *m_creases, hair, true, headTexels)};
    }

    /// The tattoos and scars of `recipe` on the skin of the head, when `isHead` says so, or of the body, painted with
    /// `paints` from `pictures`.
    [[nodiscard]] std::vector<CanvasPrint>
    marksOn(const CharacterRecipe& recipe, const SkinPaints& paints, const SkinPictures& pictures, bool isHead) const {
        if (m_marks == nullptr) {
            return {};
        }
        const auto pictureOnDevice = [&](const Print& print) -> std::optional<MarkBrushes::Picture> {
            const Picture* const picture = pictureOf(print);
            return picture != nullptr
                       ? std::optional(MarkBrushes::Picture{picture->m_texture->view(), picture->m_shape})
                       : std::nullopt;
        };
        return m_marks->prints(
            recipe,
            m_body.m_surface.m_positions,
            isHead ? paints.m_head : paints.m_body,
            SkinSheets::colourSources(pictures, isHead),
            pictureOnDevice);
    }

    bool addChartFile(std::vector<std::byte> bytes) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        std::unique_ptr<SkinCharts> charts = arrays != nullptr ? SkinCharts::create(*arrays) : nullptr;
        m_marks =
            charts != nullptr ? MarkBrushes::create(m_renderer.device(), std::move(charts), SKIN_FORMAT) : nullptr;
        return m_marks != nullptr;
    }

    bool createLooks() {
        const Rhi::TextureViewHandle scattering = m_renderer.materialDefaults().skinScatteringLookup();
        m_flexing = GpuTable::create(
            m_renderer.device(), "muscles", static_cast<std::uint32_t>(m_soft->muscles().size()), MUSCLE_ROWS);
        if (m_flexing == nullptr || !m_flexing->write(std::vector<HalfTexel>(m_soft->muscles().size() * MUSCLE_ROWS))) {
            return false;
        }
        const auto texture = [](std::string_view name, Rhi::TextureViewHandle view) {
            return Render::MaterialTexture{name, view};
        };
        const std::array samplers{
            Render::MaterialSampler{"albedoSampler", m_clamping},
            Render::MaterialSampler{"grainSampler", m_wrapping},
            Render::MaterialSampler{"lookupSampler", m_clamping}};
        const Render::MaterialOptions seen{.m_use = Render::SurfaceUse::CAMERA};
        for (const SkinPart part : {SkinPart::BODY, SkinPart::HEAD}) {
            const bool isHead = part == SkinPart::HEAD;
            std::vector<Render::MaterialTexture> textures{
                texture("muscleTexture", m_flexing->view()),
                texture(
                    "albedoTexture", m_skinSheets->view(isHead ? SkinSheet::HEAD_COLOURS : SkinSheet::BODY_COLOURS)),
                texture("reliefTexture", m_skinSheets->view(isHead ? SkinSheet::HEAD_RELIEF : SkinSheet::BODY_RELIEF)),
                texture("grainTexture", m_grainSlopes[static_cast<std::size_t>(part)]->view()),
                texture("skinScatteringLookup", scattering)};
            if (!isHead) {
                textures.push_back(texture("definitionTexture", skinPictures()[MUSCLE_PICTURE]));
                textures.push_back(texture("veinTexture", m_skinSheets->view(SkinSheet::VEINS)));
            }
            const std::string family =
                std::string(isHead ? "HumanHead" : "HumanSkin") + (m_quality.m_isLean ? "Lean" : "");
            if (!createLook(skinLookOf(part), family, textures, samplers, seen) ||
                !createShadowLook(skinLookOf(part), false)) {
                return false;
            }
        }
        return createLook(m_eyeLook, "HumanEye", {}, {}, seen);
    }

    /// The skin as it is drawn, with its muscles, its complexion and its textures.
    void describeSkin(CharacterParts& parts, const CharacterRecipe& recipe, PictureFiles& files) const {
        const std::span<const std::uint32_t> sources = m_space.surface().sources();
        const std::size_t points = m_space.surface().surfaceSize();
        parts.m_skin = {.m_shape = m_body.m_surface, .m_behind = m_skinBehind, .m_isLeftOut = m_skinLeftOut};
        parts.m_muscleNames = m_muscleNames;
        parts.m_muscles.resize(points);
        parts.m_follows.resize(points);
        parts.m_complexion.reserve(sources.size());
        for (std::size_t at = 0; at < sources.size(); ++at) {
            const std::uint32_t point = sources[at];
            const SkinVertex& vertex = m_bodyVertices[at];
            const float shows = vertex.m_muscle[1] > 0 ? 0.0f : 1.0f / 32767.0f;
            parts.m_skin.m_shape.m_positions[point] = vertex.m_position;
            parts.m_muscles[point] = vertex.m_muscle[0];
            parts.m_follows[point] = {
                std::max(static_cast<float>(vertex.m_follow[0]) * shows, 0.0f),
                static_cast<float>(vertex.m_follow[3]) * shows};
            parts.m_complexion.push_back(
                {static_cast<float>(m_space.occlusion()[point]) / 255.0f, static_cast<float>(m_isHead[at])});
        }
        parts.m_skinLook = skinLook(recipe, false);
        SkinMaps::Order order{
            .m_brushes = m_skinBrushes.get(),
            .m_paints = skinPaints(recipe, FULL_SKIN_TEXELS, FULL_SKIN_TEXELS),
            .m_pictures = skinPictures(),
            .m_marks = [this, recipe, paints = skinPaints(recipe, FULL_SKIN_TEXELS, FULL_SKIN_TEXELS)](
                           const SkinPictures& pictures,
                           bool isHead) { return marksOn(recipe, paints, pictures, isHead); },
            .m_others = {skinPictures()[MUSCLE_PICTURE]}};
        const SkinSides sides = skinSides(m_quality);
        for (std::size_t sheet = 0; sheet < sides.size(); ++sheet) {
            if (sides[sheet] >= FULL_SKIN_TEXELS || sheet == static_cast<std::size_t>(SkinSheet::VEINS)) {
                order.m_shown[sheet] = m_skinSheets->views()[sheet];
            }
        }
        for (std::size_t file = 0; file < SkinMaps::FILES; ++file) {
            order.m_files[file] = std::move(files[std::string(SKIN_PICTURES[file])]);
        }
        parts.m_skinMaps = std::make_shared<SkinMaps>(m_renderer.device(), std::move(order));
    }

    /// The textures of `piece`, whose pictures are taken from `files` when they are there.
    [[nodiscard]] std::shared_ptr<SurfaceMapsInterface>
    mapsOf(const OutfitPiece& piece, const Dyed* dyed, const GarmentDesign& design, PictureFiles& files) const {
        const Wardrobe& worn = m_wardrobe.at(piece.m_files);
        const auto file = [&](std::string_view ending) {
            return std::move(files[piece.m_files + std::string(ending)]);
        };
        ClothMaps::Order order{
            .m_normals = {.m_shown = worn.m_normals->view()},
            .m_weave = dyed != nullptr ? dyed->m_weave->view() : m_noWeave->view()};
        if (piece.isOwn()) {
            order.m_colours.m_shown = worn.m_albedo->view();
            std::vector<std::byte> bytes = file(SHAPE_ENDING);
            const std::unique_ptr<ArrayFile> arrays = bytes.empty() ? nullptr : ArrayFile::create(std::move(bytes));
            const auto picture = [&](std::string_view name) {
                const std::span<const std::byte> bytesOfPicture = std::as_bytes(arrays->array<std::uint8_t>(name));
                return std::vector<std::byte>(bytesOfPicture.begin(), bytesOfPicture.end());
            };
            if (arrays != nullptr) {
                order.m_colours.m_file = picture(OWN_COLOURS);
                order.m_normals.m_file = picture(OWN_NORMALS);
                order.m_finish = picture(OWN_FINISH);
            }
            return std::make_shared<ClothMaps>(m_renderer.device(), std::move(order));
        }
        order.m_normals.m_file = file(NORMAL_ENDING);
        if (dyed == nullptr) {
            order.m_colours = {.m_shown = worn.m_albedo->view(), .m_file = file(DIFFUSE_ENDING)};
        } else {
            const GarmentPanels& panels = worn.m_garment->panels();
            order.m_design = ClothMaps::Design{
                .m_brush = m_clothBrush.get(),
                .m_paint = bytesOf(paintFor(design, panels)),
                .m_cut = {.m_shown = worn.m_cut->view(), .m_file = file(ZONES_ENDING)},
                .m_shade = file(SHADE_ENDING),
                .m_panels = worn.m_panels->view(),
                .m_prints = [this, design, &panels](std::span<const Rhi::TextureViewHandle> cut) {
                    return printsOn(design, panels, cut);
                }};
        }
        return std::make_shared<ClothMaps>(m_renderer.device(), std::move(order));
    }

    void describeClothes(CharacterParts& parts, const CharacterRecipe& recipe, PictureFiles& files) const {
        for (const OutfitPiece& piece : m_outfit) {
            const Garment& garment = *m_wardrobe.at(piece.m_files).m_garment;
            const Dyed* const dyed = piece.m_isDesigned ? &m_dyed[piece.m_place] : nullptr;
            const GarmentDesign design =
                dyed != nullptr ? designOf(static_cast<Slot>(piece.m_place), recipe) : GarmentDesign{};
            const ClothLook look = dyed != nullptr ? clothLook(fabricLook(design), garment.panels().m_side, 0.0f)
                                   : piece.isOwn() ? picturedLook(piece.m_tint)
                                                   : clothLook(piece.m_cloth, garment.panels().m_side, 0.0f);
            parts.m_clothes.push_back(
                {.m_name = piece.name(),
                 .m_place = piece.m_place,
                 .m_layer = piece.m_wear.m_layer,
                 .m_garment = &garment,
                 .m_fitted = &m_fitted[piece.m_place],
                 .m_look = look,
                 .m_hasFinish = piece.isOwn(),
                 .m_maps = mapsOf(piece, dyed, design, files)});
        }
    }

    void describeHair(CharacterParts& parts, const CharacterRecipe& recipe) const {
        parts.m_hair = covered(recipe, combed(recipe, 1.0f)).m_hair;
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        parts.m_coils = style != m_hairdos.end() && style->second->styling().m_coils;
        parts.m_shortHair.push_back(
            {.m_group = HairGroup::SCALP,
             .m_strands = parts.m_hair.m_fringe,
             .m_roots = m_follicles->roots(HairGroup::SCALP, m_body)});
        for (const HairGroup group : SHORT_GROUPS) {
            std::vector<HairRoot> roots = m_follicles->roots(group, m_body);
            Strands strands = shortHair(group, roots, recipe);
            parts.m_shortHair.push_back(
                {.m_group = group, .m_strands = std::move(strands), .m_roots = std::move(roots)});
        }
        parts.m_inks = hairInks(recipe);
        parts.m_headMiddle = headMiddle();
        parts.m_headScale = m_scale;
    }

    static constexpr std::array<HairGroup, 4> SHORT_GROUPS{
        HairGroup::BROW,
        HairGroup::LASH,
        HairGroup::BEARD,
        HairGroup::BODY};
    static constexpr std::size_t LASH = 1;
    static constexpr std::size_t BEARD = 2;
    static_assert(SHORT_GROUPS[LASH] == HairGroup::LASH && SHORT_GROUPS[BEARD] == HairGroup::BEARD);

    ModelQuality m_quality;
    std::shared_ptr<SharedTextures> m_textures;
    Render::ForwardRenderer& m_renderer;
    const Render::MaterialShaderLibrary& m_library;
    Render::SceneGraph& m_scene;
    const BodySpace& m_space;
    SurfaceRings m_skinRings;
    std::unique_ptr<Follicles> m_follicles;
    /// By render vertex, whether it belongs to the head, 0 or 1.
    std::vector<std::uint8_t> m_isHead;
    std::unique_ptr<SoftMotion> m_soft;
    std::vector<std::string> m_muscleNames;
    std::vector<std::uint8_t> m_renderMuscles;
    std::vector<std::int16_t> m_muscleFollows;
    std::vector<std::int8_t> m_muscleWays;
    SkinLook m_skinColours{};
    /// How far each muscle is behind the body, and how far it swells.
    std::unique_ptr<GpuTable> m_flexing;
    std::size_t m_scalpHairs = 0;
    float m_mouthDarkness = 0.0f;
    std::array<std::size_t, 2> m_eyeJoints{};

    Render::Entity m_root{};
    std::vector<Render::Entity> m_joints;
    Render::SkinHandle m_bodySkin{};
    Rhi::SamplerHandle m_wrapping{};
    Rhi::SamplerHandle m_clamping{};

    std::array<std::shared_ptr<GpuTexture>, SKIN_PICTURES.size()> m_skinPictures;
    /// By `SkinPart`.
    std::array<std::shared_ptr<GpuTexture>, SKIN_PARTS> m_grainSlopes;
    std::unique_ptr<SkinBrushes> m_skinBrushes;
    std::unique_ptr<SkinSheets> m_skinSheets;
    /// What the skin was painted from last, and what is still to be painted from it.
    std::optional<SkinPaints> m_painted;
    std::vector<SkinSheet> m_sheetsLater;
    std::unique_ptr<MarkBrushes> m_marks;
    std::unique_ptr<CanvasBrush> m_clothBrush;
    std::unique_ptr<CanvasBrush> m_printBrush;
    std::array<Dyed, DESIGNED_CLOTHES.size()> m_dyed;
    std::map<std::string, Picture> m_pictures;
    /// Stands in for the weave of what is not woven.
    std::unique_ptr<GpuTexture> m_noWeave;
    std::unique_ptr<VeinNetwork> m_veinNetwork;
    std::unique_ptr<SkinDetails> m_skinDetails;
    std::unique_ptr<Creases> m_creases;
    /// The garments by their files without endings.
    std::map<std::string, Wardrobe> m_wardrobe;
    /// The garments of the wardrobe, the one wanted last at the end.
    std::vector<std::string> m_garmentsKept;
    std::vector<std::string> m_given;

    /// By `SkinPart`.
    std::array<Look, SKIN_PARTS> m_skinLooks;
    Look m_eyeLook;

    Piece m_bodyPiece;
    Piece m_eyePiece;
    /// The garments worn, by their places in `SoftMotion`, and the files of each; empty where there is none.
    std::array<Piece, PLACES> m_clothes;
    std::array<std::string, PLACES> m_shownCloth{};
    std::vector<OutfitPiece> m_outfit;
    std::array<std::size_t, 2> m_footJoints{};
    std::array<Growth, SHORT_GROUPS.size()> m_short;
    Growth m_scalp;
    /// The fine hair along the edge of the head's.
    Growth m_fringe;
    /// The middle of the head that the hair is on.
    Vec3 m_wornAround{};

    BodyShape m_body;
    float m_scale = 1.0f;
    Soles m_soles{};
    float m_lift = 0.0f;
    CharacterPlace m_place{};
    std::vector<SkinVertex> m_bodyVertices;
    /// The skin that clothes lie over.
    std::vector<bool> m_under;
    /// How far behind its place each point of the skin is drawn: more than 0 for all that is not bare.
    std::vector<float> m_skinBehind;
    /// The skin that is left out, because clothes hide it.
    std::vector<bool> m_skinLeftOut;
    std::array<FittedCloth, PLACES> m_fitted;
    std::vector<WornCloth> m_worn;
    /// The skin and the clothes on it but for the outerwear, and how far behind its place each of their points puts
    /// what lies over it.
    ClothLayers m_layers;
    std::vector<float> m_layersBehind;
    std::vector<SurfaceShape> m_outerwear;
    /// The same with the outerwear, once something lies over that.
    std::optional<ClothLayers> m_allLayers;
    std::vector<float> m_allLayersBehind;
    ClothLayers m_skinLayer;
    /// The skin under what is worn on the hands, and that under what lies over the sleeves too.
    std::vector<bool> m_gloved;
    std::vector<bool> m_gauntleted;
    /// The skin with what is worn on the hands under the sleeves, if anything is.
    std::optional<ClothLayers> m_wristLayers;
    /// The sleeves that make room for what is worn on the wrists.
    std::vector<PushedSleeve> m_sleeves;
    std::array<ForearmJoints, 2> m_forearmJoints{};
    std::map<AccessoryKind, std::unique_ptr<Accessory>> m_accessories;
    std::vector<FittedAccessory> m_adorned;
    std::vector<SidedAccessory> m_aside;
    Adornment m_solids;
    Adornment m_glasses;
    /// How far the hair worn reaches.
    std::optional<HairCover> m_cover;
    std::shared_ptr<HeadSpace> m_headSpace;
    /// The map of the shoulders for the shaders, with its first direction once more at the end.
    std::unique_ptr<GpuTable> m_shoulderReaches;
    std::vector<HalfTexel> m_shoulderTexels;
    std::map<HairStyle, std::unique_ptr<Hairdo>> m_hairdos;
    HairShade m_shade;
    /// The share of the light that reaches each point of the skin through the hair.
    std::vector<float> m_lightThroughHair;
    /// How far the hair's guides have swung: a row per guide.
    std::unique_ptr<GpuTable> m_swing;
    std::vector<HalfTexel> m_swingTexels;
    float m_scalpRoughness = 0.35f;
    EyeLook m_eyeColours{};

    std::optional<CharacterRecipe> m_recipe;
    bool m_beardLater = false;
    bool m_combsLater = false;
    /// The head's hair, combed for the recipe but not worn yet.
    std::optional<WornHair> m_combed;
    std::optional<CoveredHair> m_covered;
    std::optional<LaidHair> m_laid;
    ModelDetail m_detail{};
    ModelTimings m_timings{};
};

CharacterModel::CharacterModel(std::unique_ptr<State> state) : m_state(std::move(state)) {
}

CharacterModel::~CharacterModel() = default;

std::unique_ptr<CharacterModel> CharacterModel::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    Render::SceneGraph& scene,
    const ArrayFile& body,
    const BodySpace& space,
    const ModelQuality& quality,
    std::shared_ptr<SharedTextures> textures) {
    auto state = std::make_unique<State>(renderer, library, scene, space, quality, std::move(textures));
    state->m_follicles = Follicles::create(body, space.surface().surfaceSize());
    const std::span<const std::uint8_t> isHead = body.array<std::uint8_t>("renderIsHead");
    const std::optional<std::size_t> left = space.findJoint("eye.L");
    const std::optional<std::size_t> right = space.findJoint("eye.R");
    const std::array feet{space.findJoint("foot.L"), space.findJoint("foot.R")};
    const std::array elbows{space.findJoint("lowerarm01.L"), space.findJoint("lowerarm01.R")};
    const std::array wrists{space.findJoint("wrist.L"), space.findJoint("wrist.R")};
    const auto isFound = [](const std::optional<std::size_t>& joint) { return joint.has_value(); };
    const std::span<const std::uint8_t> renderMuscles = body.array<std::uint8_t>("renderMuscles");
    const std::span<const std::int16_t> follows = body.array<std::int16_t>("renderMuscleFollows");
    const std::span<const std::int8_t> ways = body.array<std::int8_t>("renderMuscleWays");
    const std::size_t renderVertices = space.surface().sources().size();
    std::unique_ptr<SoftMotion> soft = SoftMotion::create(body, space);
    if (soft == nullptr || renderMuscles.size() != renderVertices || follows.size() != renderVertices * FOLLOWS ||
        ways.size() != renderVertices * WAYS) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=muscles");
        return nullptr;
    }
    if (state->m_follicles == nullptr || isHead.size() != space.surface().sources().size() || !left.has_value() ||
        !right.has_value() || !std::ranges::all_of(feet, isFound) || !std::ranges::all_of(elbows, isFound) ||
        !std::ranges::all_of(wrists, isFound)) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=data");
        return nullptr;
    }
    state->m_isHead.assign(isHead.begin(), isHead.end());
    state->m_soft = std::move(soft);
    state->m_muscleNames = body.lines("muscles");
    state->m_renderMuscles.assign(renderMuscles.begin(), renderMuscles.end());
    state->m_muscleFollows.assign(follows.begin(), follows.end());
    state->m_muscleWays.assign(ways.begin(), ways.end());
    state->m_eyeJoints = {*left, *right};
    state->m_footJoints = {*feet[0], *feet[1]};
    state->m_forearmJoints = {
        State::ForearmJoints{*elbows[0], *wrists[0]}, State::ForearmJoints{*elbows[1], *wrists[1]}};
    state->m_body = space.shape({});
    state->m_scalpHairs = state->m_follicles->roots(HairGroup::SCALP, state->m_body).size();
    state->m_skinBrushes = SkinBrushes::create(renderer.device());
    state->m_skinSheets =
        state->m_skinBrushes != nullptr ? SkinSheets::create(*state->m_skinBrushes, skinSides(quality)) : nullptr;
    state->m_clothBrush = CanvasBrush::create(
        renderer.device(), "clothCanvas", Junk::Shaders::ClothCanvas::package(), Rhi::TextureFormat::RGBA8_UNORM_SRGB);
    state->m_printBrush = CanvasBrush::create(
        renderer.device(),
        "clothPrint",
        Junk::Shaders::ClothPrint::package(),
        Rhi::TextureFormat::RGBA8_UNORM_SRGB,
        {.m_isPrint = true});
    state->m_noWeave = GpuTexture::create(
        renderer.device(),
        "noWeave",
        {.m_width = 1, .m_height = 1, .m_texels = {128, 128, 255, 255}},
        GpuTexture::Kind::VALUES);
    state->m_shoulderReaches =
        GpuTable::create(renderer.device(), "shoulders", ShoulderMap::AROUND + 1, ShoulderMap::RISES);
    state->m_shoulderTexels.resize((ShoulderMap::AROUND + 1) * ShoulderMap::RISES);
    if (state->m_skinSheets == nullptr || state->m_clothBrush == nullptr || state->m_printBrush == nullptr ||
        state->m_noWeave == nullptr || state->m_shoulderReaches == nullptr || !state->createSkeleton() ||
        !state->createSamplers()) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<CharacterModel>(new CharacterModel(std::move(state)));
}

std::vector<std::string> CharacterModel::missingFiles(const CharacterRecipe& recipe) const {
    std::vector<std::string> wanted{
        std::string(VEIN_FILE), std::string(CREASE_FILE), std::string(HEAD_FILE), std::string(SKIN_FILE)};
    wanted.insert(wanted.end(), SKIN_PICTURES.begin(), SKIN_PICTURES.end());
    const std::string_view style = hairFile(recipe.m_hairStyle);
    if (!style.empty()) {
        wanted.push_back(std::string(HAIR_DIRECTORY) + std::string(style) + ".mdca");
    }
    const auto isGiven = [&](const std::string& name) {
        return std::ranges::find(m_state->m_given, name) != m_state->m_given.end();
    };
    std::vector<std::string> own;
    for (const OwnGarment& garment : recipe.m_garments) {
        if (!garment.m_name.empty()) {
            own.push_back(garmentFile(garment.m_name));
        }
    }
    wanted.insert(wanted.end(), own.begin(), own.end());
    if (std::ranges::all_of(own, isGiven)) {
        for (const OutfitPiece& piece : m_state->outfit(recipe)) {
            for (const std::string_view ending : endingsOf(piece)) {
                wanted.push_back(piece.m_files + std::string(ending));
            }
        }
    }
    if (hasMarks(recipe)) {
        wanted.emplace_back(CHART_FILE);
    }
    for (const WornAccessory& worn : wornTogether(recipe.m_accessories)) {
        const std::string name(accessoryFile(worn.m_kind));
        wanted.push_back(std::string(ACCESSORY_DIRECTORY) + name + std::string(SHAPE_ENDING));
    }
    const std::vector<std::string> pictures = State::picturesOf(recipe);
    wanted.insert(wanted.end(), pictures.begin(), pictures.end());
    std::erase_if(wanted, isGiven);
    return wanted;
}

bool CharacterModel::addFile(std::string_view name, std::vector<std::byte> bytes) {
    bool read = false;
    if (const auto picture = std::ranges::find(SKIN_PICTURES, name); picture != SKIN_PICTURES.end()) {
        read = m_state->addSkinPicture(static_cast<SkinPicture>(picture - SKIN_PICTURES.begin()), bytes);
    } else if (name == CREASE_FILE) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        m_state->m_creases = arrays != nullptr ? Creases::create(*arrays) : nullptr;
        read = m_state->m_creases != nullptr;
    } else if (name == VEIN_FILE) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        m_state->m_veinNetwork = arrays != nullptr ? VeinNetwork::create(*arrays) : nullptr;
        read = m_state->m_veinNetwork != nullptr;
    } else if (name == SKIN_FILE) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        m_state->m_skinDetails = arrays != nullptr ? SkinDetails::create(*arrays) : nullptr;
        read = m_state->m_skinDetails != nullptr;
    } else if (name == CHART_FILE) {
        read = m_state->addChartFile(std::move(bytes));
    } else if (name.starts_with(HAIR_DIRECTORY)) {
        read = m_state->addHairFile(name, std::move(bytes));
    } else if (name.starts_with(GARMENT_DIRECTORY)) {
        read = m_state->addGarmentFile(name, bytes);
    } else if (name.starts_with(OWN_GARMENT_DIRECTORY)) {
        read = m_state->addOwnGarment(name, std::move(bytes));
    } else if (name.starts_with(ACCESSORY_DIRECTORY)) {
        read = m_state->addAccessoryFile(name, std::move(bytes));
    } else if (name.starts_with(PICTURE_DIRECTORY)) {
        read = m_state->addPictureFile(name, bytes);
    }
    if (!read) {
        JUNK_LOG_ERROR(TAG, "addFileFailed: name=", name);
        return false;
    }
    m_state->m_given.emplace_back(name);
    return true;
}

bool CharacterModel::show(const CharacterRecipe& recipe) {
    State& state = *m_state;
    const std::optional<CharacterRecipe> before = std::exchange(state.m_recipe, recipe);
    const bool first = !before.has_value();
    const std::vector<OutfitPiece> outfit = state.outfit(recipe);
    const bool newBody = first || !sameBody(*before, recipe) || coversChest(state.m_outfit) != coversChest(outfit);
    const bool newShoulders = first || standsOffShoulders(state.m_outfit) != standsOffShoulders(outfit);
    const bool newHeadwear = State::headwearOf(state.m_outfit) != State::headwearOf(outfit);
    const bool newClothes =
        first || !sameClothes(*before, recipe) || State::onWrists(*before) != State::onWrists(recipe);
    if (first && !state.createLooks()) {
        state.m_recipe.reset();
        return false;
    }
    bool shown = true;
    if (newBody) {
        const Stopwatch watch;
        shown = state.shapeBody(recipe);
        state.m_scale = state.m_body.m_eyes[0].m_radius / TEMPLATE_EYE_RADIUS;
        shown = shown && state.dress(recipe);
        state.m_timings.m_body = watch.milliseconds();
    } else if (newClothes) {
        shown = state.dress(recipe);
    }
    if (newBody || newShoulders) {
        state.fitHead(recipe);
    }
    if (newBody && !first) {
        state.carryHair();
    }
    if (newBody || newClothes || !sameShortHair(*before, recipe)) {
        const bool newPerson = newBody && (newClothes || !sameShortHair(*before, recipe));
        state.m_beardLater = newPerson && !first && recipe.m_beardStyle != BeardStyle::SHAVEN;
        for (std::size_t index = 0; index < State::SHORT_GROUPS.size(); ++index) {
            shown = ((index == State::BEARD && state.m_beardLater) || state.growShort(index, recipe)) && shown;
        }
    }
    shown = state.dye(recipe) && shown;
    state.colourSkin(recipe);
    state.colourEyes(recipe);
    state.colourHair(recipe);
    const bool newScalp = first || !sameScalp(*before, recipe);
    if (first || (!newBody && newScalp)) {
        shown = state.wearHair(
                    recipe, state.laidOut(recipe, state.covered(recipe, state.combed(recipe, state.pointShare())))) &&
                shown;
        state.m_combsLater = false;
        state.dropCombedHair();
    } else if (newBody || newShoulders || newHeadwear || state.pressing(*before) != state.pressing(recipe)) {
        state.m_combsLater = true;
        state.dropCombedHair();
    }
    if (newBody || newClothes || newScalp || before->m_accessories != recipe.m_accessories) {
        shown = state.adorn(recipe) && shown;
    }
    shown = state.paintSkin(recipe, first || !sameMarks(*before, recipe) || (newBody && hasMarks(recipe))) && shown;
    state.applyDetail();
    return shown;
}

bool CharacterModel::refine() {
    State& state = *m_state;
    if (!state.m_recipe.has_value()) {
        return false;
    }
    if (!state.m_sheetsLater.empty()) {
        state.paintSheet();
    } else if (std::exchange(state.m_beardLater, false)) {
        if (!state.growShort(State::BEARD, *state.m_recipe)) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=beard");
        }
        state.applyDetail();
    } else if (std::exchange(state.m_combsLater, false)) {
        state.m_combed = state.combed(*state.m_recipe, state.pointShare());
    } else if (std::optional<WornHair> combed = std::exchange(state.m_combed, std::nullopt); combed.has_value()) {
        state.m_covered = state.covered(*state.m_recipe, *std::move(combed));
    } else if (auto covered = std::exchange(state.m_covered, std::nullopt); covered.has_value()) {
        state.m_laid = state.laidOut(*state.m_recipe, *std::move(covered));
    } else if (std::optional<State::LaidHair> hair = std::exchange(state.m_laid, std::nullopt); hair.has_value()) {
        if (!state.wearHair(*state.m_recipe, *std::move(hair)) || !state.adorn(*state.m_recipe)) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=hair");
        }
        state.applyDetail();
    }
    return state.m_beardLater || state.m_combsLater || state.m_combed.has_value() || state.m_covered.has_value() ||
           state.m_laid.has_value();
}

void CharacterModel::setDetail(const ModelDetail& detail) {
    State& state = *m_state;
    const float before = State::pixelsOf(state.m_detail);
    const bool sameHair =
        state.m_detail.m_hair == detail.m_hair && state.m_detail.m_pixelsPerMetre == detail.m_pixelsPerMetre;
    const ModelDetail shown = std::exchange(state.m_detail, detail);
    const float ratio = State::pixelsOf(detail) / before;
    if (sameHair && ratio < DETAIL_STEP && ratio * DETAIL_STEP > 1.0f) {
        state.m_detail = shown;
        return;
    }
    state.applyDetail();
}

void CharacterModel::setPlace(const CharacterPlace& place) noexcept {
    m_state->m_place = place;
}

Transform CharacterModel::standing() const {
    return {.translation = m_state->stands(), .rotation = turnOf(m_state->m_place)};
}

void CharacterModel::pose(const Animator& animator, float seconds) {
    State& state = *m_state;
    state.paintSheet();
    state.m_scene.setLocalTransform(state.m_root, standing());
    const std::span<const Transform> locals = animator.locals();
    for (std::size_t joint = 0; joint < locals.size(); ++joint) {
        state.m_scene.setLocalTransform(state.m_joints[joint], locals[joint]);
    }
    state.m_soft->advance(animator, seconds, state.m_place);
    state.showMuscles();
    state.fillVeins(animator.globals()[state.m_soft->joints().m_chest].translation.y + state.stands().y);
    state.showSway();
    state.showShoulders();
    state.showSwing();
    state.lightTeeth(animator.mouthOpen());
    const Vec3 middle =
        transformPoint(state.m_soft->moved()[state.m_soft->joints().m_head], state.headMiddle()) + state.stands();
    State::set(state.m_scalp.m_look, "head", Vec4::fromVec3(middle, 1.0f));
    State::upload(state.m_scalp.m_look);
    State::set(state.m_eyeLook, "lids", state.lidsAt(animator.lidsClosed(), animator.gazePitch()));
    State::upload(state.m_eyeLook);
}

const BodyShape& CharacterModel::body() const noexcept {
    return m_state->m_body;
}

std::span<const WornCloth> CharacterModel::wornClothes() const noexcept {
    return m_state->m_worn;
}

const FittedAccessory* CharacterModel::wornAccessory(AccessoryKind kind, WornSide side) const noexcept {
    const auto found = std::ranges::find_if(m_state->m_adorned, [&](const FittedAccessory& fitted) {
        return fitted.m_worn.m_kind == kind && (!hasSides(kind) || fitted.m_worn.m_side == side);
    });
    return found == m_state->m_adorned.end() ? nullptr : &*found;
}

bool CharacterModel::setAside(AccessoryKind kind, WornSide side, bool isAside) {
    std::vector<SidedAccessory>& aside = m_state->m_aside;
    const SidedAccessory accessory{kind, hasSides(kind) ? side : WornSide::LEFT};
    std::erase(aside, accessory);
    if (isAside) {
        aside.push_back(accessory);
    }
    return m_state->showAdornments();
}

const Soles& CharacterModel::soles() const noexcept {
    return m_state->m_soles;
}

const ModelTimings& CharacterModel::timings() const noexcept {
    return m_state->m_timings;
}

std::vector<std::string> CharacterModel::reducedFiles() const {
    const State& state = *m_state;
    std::vector<std::string> files;
    if (state.m_quality.m_skinTexels < FULL_SKIN_TEXELS) {
        files.assign(SKIN_PICTURES.begin(), SKIN_PICTURES.begin() + SkinMaps::FILES);
    }
    for (const OutfitPiece& piece : state.m_outfit) {
        if (state.m_quality.m_pictureTexels >= FULL_PICTURE_TEXELS) {
            break;
        }
        for (const std::string_view ending : endingsOf(piece)) {
            if (piece.isOwn() || (ending != SHAPE_ENDING && ending != PANELS_ENDING)) {
                files.push_back(piece.m_files + std::string(ending));
            }
        }
    }
    return files;
}

CharacterParts CharacterModel::parts(PictureFiles files) const {
    const State& state = *m_state;
    const CharacterRecipe recipe = state.m_recipe.value_or(CharacterRecipe{});
    CharacterParts parts{
        .m_body = &state.m_body, .m_soft = state.m_soft.get(), .m_soles = state.m_soles, .m_worn = state.m_worn};
    state.describeSkin(parts, recipe, files);
    parts.m_eyeLook = {.m_iris = state.m_eyeColours.m_iris, .m_lids = state.lidsAt(0.0f, 0.0f)};
    parts.m_eyeJoints = state.m_eyeJoints;
    state.describeClothes(parts, recipe, files);
    parts.m_accessories = state.m_adorned;
    state.describeHair(parts, recipe);
    return parts;
}

float CharacterModel::work(const ModelDetail& detail, float picture) const noexcept {
    return m_state->work(detail, picture);
}

std::size_t CharacterModel::triangleCount() const noexcept {
    const State& state = *m_state;
    std::size_t triangles = 0;
    const auto count = [&](const State::Piece& piece) {
        triangles += piece.m_mesh == nullptr ? 0 : piece.m_mesh->drawnTriangles();
    };
    count(state.m_bodyPiece);
    count(state.m_eyePiece);
    std::ranges::for_each(state.m_clothes, count);
    count(state.m_solids.m_piece);
    count(state.m_glasses.m_piece);
    std::ranges::for_each(state.m_short, [&](const State::Growth& growth) { count(growth.m_piece); });
    count(state.m_fringe.m_piece);
    count(state.m_scalp.m_piece);
    return triangles;
}

}  // namespace MakersDozen::Creator
