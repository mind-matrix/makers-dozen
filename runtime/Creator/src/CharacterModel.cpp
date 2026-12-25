#include "MakersDozen/Creator/CharacterModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <utility>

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
#include "Junk/Shaders/CreatorStudioVariants.h"
#include "Junk/Shaders/HumanClothLeanVariants.h"
#include "Junk/Shaders/HumanClothVariants.h"
#include "Junk/Shaders/HumanEyeVariants.h"
#include "Junk/Shaders/HumanHairCasterVariants.h"
#include "Junk/Shaders/HumanHairVariants.h"
#include "Junk/Shaders/HumanSkinLeanVariants.h"
#include "Junk/Shaders/HumanSkinVariants.h"
#include "Junk/Shaders/SkinCanvas.h"
#include "Junk/Shaders/VeinCanvas.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/ClothPaint.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/FabricWeave.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/HairMotion.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/Hems.h"
#include "MakersDozen/Creator/MuscleMotion.h"
#include "MakersDozen/Creator/ShortHair.h"
#include "MakersDozen/Creator/ShoulderMap.h"
#include "MakersDozen/Creator/SkinPaint.h"
#include "MakersDozen/Creator/SurfaceRings.h"
#include "MakersDozen/Creator/VeinNetwork.h"
#include "Noise.h"
#include "StrandSheet.h"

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
/// The images the skin is painted from, in the order in which `SkinCanvas.slang` binds them.
constexpr std::array<std::string_view, 4> SKIN_IMAGES{
    "skins/tones.png",
    "skins/detail.jpg",
    "skins/marks.png",
    "skins/regions.png"};
constexpr std::string_view GARMENT_DIRECTORY = "garments/";
constexpr std::string_view HAIR_DIRECTORY = "hair/";
constexpr std::string_view HEAD_FILE = "hair/head.mdca";
constexpr std::string_view SURFACE_FILE = "skin_surface.png";
constexpr std::string_view PORE_FILE = "skin_pores.png";
constexpr std::string_view MUSCLE_FILE = "skin_muscles.png";
constexpr std::string_view VEIN_FILE = "veins.mdca";
/// The images the veins are painted from, in the order in which `VeinCanvas.slang` binds them.
constexpr std::array<std::string_view, 2> VEIN_IMAGES{"skin_veins_0.png", "skin_veins_1.png"};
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
constexpr float SKULL_HALF_WIDTH = 0.0735f;
constexpr float SKULL_HOLD = 0.45f;
constexpr float HAIR_GAP = 0.004f;
/// How far hair stays off the shoulders and their clothes, in metres.
constexpr float OFF_THE_SHOULDERS = 0.005f;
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
constexpr std::size_t THIGHS = 2;
/// A limb takes two texels of the last row: either end and its radius. The limbs at rest follow.
constexpr std::size_t LIMB_TEXELS = 2;
/// How far cloth stays off the thighs, in metres.
constexpr float THIGH_CLEARANCE = 0.008f;
/// How the air of the studio moves by itself, in metres a second.
constexpr Vec3 DRAUGHT{0.25f, 0.0f, -0.35f};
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
/// How strongly a garment's normal texture shows.
constexpr float FOLD_STRENGTH = 0.9f;
/// How many triangles inwards from the edges of trousers and shoes the skin under them is still drawn.
constexpr int BARE_RINGS = 3;
/// How far under the hems of trousers a shoe starts to count as lying under them, in metres. No less than what the
/// shaders put behind it, or parts of the shoe would trade places.
constexpr float COVER_REACH = 0.04f;
/// How many triangles inwards from the hem of a top the skin and the cloth under it are still drawn.
constexpr int HEM_RINGS = 9;
/// How many triangles outwards from the edges of the clothes the skin still counts as lying under them.
constexpr int EDGE_RINGS = 2;
/// How far behind its place skin under clothes is drawn, as a share of what the shaders can do. No more than it takes
/// to stay under a hem, or the far side of a wide sleeve would show in front of the arm.
constexpr float SKIN_BEHIND = 0.25f;
/// The same for trousers well inside of a top, and how much further than that the skin under them is.
constexpr float TROUSERS_BEHIND = 1.0f - SKIN_BEHIND;
/// The share of its thickness a top keeps where an arm leans on it.
constexpr float TOP_FIRMNESS = 0.45f;
/// As large as the maps of the veins, which are read texel by texel.
constexpr std::uint32_t VEIN_SIZE = 1024;
/// How much darker hair is where it leaves the skin.
constexpr float ROOT_SHADE = 0.7f;
constexpr float SCALP_ROOT_WIDTH = 0.75f;
constexpr Vec3 GREY_HAIR{0.50f, 0.49f, 0.475f};

/// A garment's files and what does not depend on its design.
struct ClothStyle {
    std::string_view m_name{};
    /// How far it stands off the shoulders, in metres.
    float m_onShoulders = 0.0f;
    /// Whether it is painted after a design; otherwise it has a picture and a cloth of its own.
    bool m_isDesigned = true;
    FabricLook m_cloth{};
};

constexpr std::array<ClothStyle, static_cast<std::size_t>(TopGarment::COUNT)> TOPS{{
    {},
    {.m_name = "tee", .m_onShoulders = 0.018f},
    {.m_name = "fitted_tee", .m_onShoulders = 0.010f},
    {.m_name = "crop_top", .m_onShoulders = 0.010f},
    {.m_name = "sleeveless_top", .m_onShoulders = 0.012f},
    {.m_name = "long_sleeved_tee", .m_onShoulders = 0.014f},
    {.m_name = "sweater", .m_onShoulders = 0.022f},
    {.m_name = "shirt", .m_onShoulders = 0.018f},
    {.m_name = "blouse", .m_onShoulders = 0.018f},
    {.m_name = "dress", .m_onShoulders = 0.010f},
    {.m_name = "field_jacket", .m_onShoulders = 0.030f},
    {.m_name = "coat", .m_onShoulders = 0.030f},
    {.m_name = "suit_jacket", .m_onShoulders = 0.030f},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(BottomGarment::COUNT)> BOTTOMS{{
    {.m_name = "jeans"},
    {.m_name = "slim_jeans"},
    {.m_name = "leggings"},
    {.m_name = "cycling_shorts"},
    {.m_name = "skirt"},
    {.m_name = "long_skirt"},
    {.m_name = "denim_shorts"},
    {.m_name = "sport_shorts"},
    {.m_name = "suit_trousers"},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(Footwear::COUNT)> SHOES{{
    {},
    {.m_name = "leather_shoes",
     .m_isDesigned = false,
     .m_cloth = {.m_roughness = 0.42f, .m_fibres = 0.0f, .m_reflectance = 0.045f, .m_depth = 0.0f}},
    {.m_name = "trainers",
     .m_isDesigned = false,
     .m_cloth = {.m_roughness = 0.72f, .m_fibres = 0.04f, .m_depth = 0.0f}},
}};

/// Everyone has teeth. They are bound to the head as shoes are to the feet.
constexpr ClothStyle TEETH{
    .m_name = "teeth",
    .m_isDesigned = false,
    .m_cloth = {.m_roughness = 0.26f, .m_fibres = 0.0f, .m_reflectance = 0.045f, .m_depth = 0.0f}};

std::span<const std::string_view> endingsOf(const ClothStyle& style) {
    return style.m_isDesigned ? std::span<const std::string_view>(DESIGNED_ENDINGS)
                              : std::span<const std::string_view>(FINISHED_ENDINGS);
}

enum class Slot : std::size_t {
    TOP,
    BOTTOM,
    SHOES,
    TEETH,
    COUNT,
};

constexpr std::size_t SLOTS = static_cast<std::size_t>(Slot::COUNT);
constexpr std::array<std::size_t, SLOTS> DRESSING_ORDER{3, 2, 1, 0};
constexpr std::array<float, SLOTS> CLOTH_CLEARANCE{0.0042f, 0.0030f, 0.0f, 0.0f};
/// The top and the bottom are painted after a design.
constexpr std::size_t DESIGNED_SLOTS = 2;
constexpr std::array<Slot, DESIGNED_SLOTS> DESIGNED{Slot::TOP, Slot::BOTTOM};

const GarmentDesign& designOf(Slot slot, const CharacterRecipe& recipe) {
    return slot == Slot::TOP ? recipe.m_topDesign : recipe.m_bottomDesign;
}

struct SkinVertex {
    Vec3 m_position{};
    std::array<std::int16_t, 4> m_normal{};
    std::array<std::int16_t, 4> m_tangent{};
    std::array<std::uint16_t, 2> m_uv{};
    JointInfluences m_influences{};
    /// Occlusion, thinness, curvature and blush.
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
    /// clothes, and whether it is a sleeve's.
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

/// The colour hair of `darkness` and `redness` lets through, from how strongly its two pigments absorb light.
Vec3 hairColour(float darkness, float redness) {
    constexpr Vec3 BROWN{0.506f, 0.841f, 1.653f};
    constexpr Vec3 RED{0.343f, 1.600f, 4.000f};
    const float pigment = -std::log(std::max(1.0f - darkness, 0.012f)) + 0.05f;
    const float red = std::clamp(std::pow(redness, 1.5f) * 1.1f, 0.0f, 0.95f);
    const Vec3 absorbs = BROWN * (pigment * (1.0f - red)) + RED * (pigment * red * 0.75f);
    const auto passes = [](float value) { return std::exp(-std::sqrt(value) * 2.75f); };
    const Vec3 clear{passes(absorbs.x), passes(absorbs.y), passes(absorbs.z)};
    const float black = std::clamp((darkness - 0.80f) / 0.18f, 0.0f, 1.0f) * 0.85f;
    return clear * (1.0f - black) + Vec3{0.0085f, 0.0066f, 0.0056f} * black;
}

/// What the painted skin is multiplied by for a skin tone from -1, fairer, to 1, darker.
Vec3 skinPigment(float tone) {
    constexpr Vec3 ABSORBS{0.62f, 1.00f, 1.42f};
    const float amount = tone > 0.0f ? tone * 1.15f : tone * 0.34f;
    return {std::exp(-ABSORBS.x * amount), std::exp(-ABSORBS.y * amount), std::exp(-ABSORBS.z * amount)};
}

/// Whether two recipes give the same body and fitted clothes.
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

/// How far the clothes on the shoulders stand off the skin.
float clothing(const CharacterRecipe& recipe) {
    const float usual = TOPS[static_cast<std::size_t>(wornTop(recipe))].m_onShoulders;
    return usual > 0.0f ? usual + std::max(recipe.m_topDesign.m_looseness, 0.0f) * 0.012f : 0.0f;
}

/// Whether two recipes wear clothes of the same shape and fabric.
bool sameClothes(const CharacterRecipe& a, const CharacterRecipe& b) {
    const auto alike = [](const GarmentDesign& one, const GarmentDesign& other) {
        return one.m_looseness == other.m_looseness && one.m_fabric == other.m_fabric;
    };
    return wornTop(a) == wornTop(b) && wornBottom(a) == wornBottom(b) && a.m_footwear == b.m_footwear &&
           alike(a.m_topDesign, b.m_topDesign) && alike(a.m_bottomDesign, b.m_bottomDesign);
}

bool sameScalp(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_hairStyle == b.m_hairStyle && a.m_hairLength == b.m_hairLength && a.m_hairDensity == b.m_hairDensity &&
           a.m_recession == b.m_recession;
}

bool sameShortHair(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_beardStyle == b.m_beardStyle && a.m_beardLength == b.m_beardLength &&
           a.m_browThickness == b.m_browThickness && a.m_lashLength == b.m_lashLength && a.m_bodyHair == b.m_bodyHair;
}

/// Whether two recipes paint the same skin texture.
bool samePaint(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_ageYears == b.m_ageYears && a.m_gender == b.m_gender && a.m_african == b.m_african &&
           a.m_asian == b.m_asian && a.m_caucasian == b.m_caucasian && a.m_freckles == b.m_freckles &&
           a.m_hairStyle == b.m_hairStyle && a.m_recession == b.m_recession && a.m_beardStyle == b.m_beardStyle &&
           a.m_hairDarkness == b.m_hairDarkness && a.m_hairRedness == b.m_hairRedness &&
           a.m_hairDensity == b.m_hairDensity && a.m_browThickness == b.m_browThickness;
}

/// Whether two recipes have the same veins, however full.
bool sameVeins(const CharacterRecipe& a, const CharacterRecipe& b) {
    return a.m_veinPattern == b.m_veinPattern && a.m_veinProminence == b.m_veinProminence && a.m_gender == b.m_gender &&
           a.m_ageYears == b.m_ageYears && a.m_muscle == b.m_muscle;
}

/// A texture painted for each character from images all characters share.
template <std::size_t SOURCES>
struct PaintedTexture {
    std::unique_ptr<CanvasBrush> m_brush;
    std::unique_ptr<Canvas> m_canvas;
    std::array<std::unique_ptr<GpuTexture>, SOURCES> m_sources;

    /// Makes `size` texels square of texture for the shader package `bytes`, which reads a `Paint`.
    template <typename Paint>
    bool create(
        Rhi::RenderDeviceInterface& device,
        std::string_view label,
        std::span<const std::byte> bytes,
        Rhi::TextureFormat format,
        std::uint32_t size) {
        m_brush = CanvasBrush::create(device, label, bytes, format);
        m_canvas = m_brush != nullptr ? Canvas::create(*m_brush, label, size, size, sizeof(Paint)) : nullptr;
        return m_canvas != nullptr;
    }

    template <typename Paint>
    bool paint(const Paint& paint) {
        std::array<Rhi::TextureViewHandle, SOURCES> views{};
        for (std::size_t index = 0; index < SOURCES; ++index) {
            views[index] = m_sources[index] != nullptr ? m_sources[index]->view() : Rhi::TextureViewHandle{};
        }
        return m_canvas->paint(std::as_bytes(std::span(&paint, 1)), views);
    }
};

class Stopwatch final {
public:
    [[nodiscard]] float milliseconds() const {
        return std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - m_start).count();
    }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

}  // namespace

std::vector<Render::MaterialShaderSource> shaderSources() {
    std::vector<Render::MaterialShaderSource> sources;
    for (const std::span<const Render::MaterialShaderSource> family :
         {Junk::Shaders::HumanSkinVariants::sources(),
          Junk::Shaders::HumanEyeVariants::sources(),
          Junk::Shaders::HumanSkinLeanVariants::sources(),
          Junk::Shaders::HumanClothVariants::sources(),
          Junk::Shaders::HumanClothLeanVariants::sources(),
          Junk::Shaders::HumanHairVariants::sources(),
          Junk::Shaders::HumanHairCasterVariants::sources(),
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
                .m_clothTexels = 1024,
                .m_pictureTexels = 512,
                .m_garments = SLOTS,
                .m_anisotropy = 4};
        case Render::QualityTier::MEDIUM:
            break;
        case Render::QualityTier::HIGH:
            return {.m_clothTexels = 2048, .m_garments = 16, .m_anisotropy = 16};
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
        /// How far the head has moved at rest since the hair was grown on it.
        Vec3 m_carried{};
    };

    /// Hair combed for a head, how it shades itself and the skin, and the sheets its strands are drawn from.
    struct LaidHair {
        WornHair m_hair{};
        HairShade m_shade{};
        StrandSheet m_strands{};
        StrandSheet m_fringe{};
    };

    struct Wardrobe {
        std::unique_ptr<Garment> m_garment{};
        /// The picture of a garment that is not painted after a design.
        std::unique_ptr<GpuTexture> m_albedo{};
        std::unique_ptr<GpuTexture> m_normals{};
        /// What a design is painted on: `cutTexture` and `panelTexture` of `ClothCanvas.slang`.
        std::unique_ptr<GpuTexture> m_cut{};
        std::unique_ptr<GpuTexture> m_panels{};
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

    /// The shoes being put on.
    struct WornShoes {
        const ClothStyle* m_style = nullptr;
        SurfaceShape m_shape{};
        /// How much each of the surface's vertices lies under the trousers.
        std::vector<float> m_covers{};
        /// Which are left out, because the trousers lie on them.
        std::vector<bool> m_isTucked{};
    };

    /// The trousers or skirt being put on.
    struct WornBottom {
        const Garment* m_garment = nullptr;
        /// What each vertex of its surface lies over.
        std::vector<ClothLayers::Footing> m_footings{};
    };

    State(
        Render::ForwardRenderer& renderer,
        const Render::MaterialShaderLibrary& library,
        Render::SceneGraph& scene,
        const BodySpace& space,
        const ModelQuality& quality) :
            m_quality(quality),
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
        clearGrowth(m_scalp);
        std::ranges::for_each(m_short, [this](Growth& growth) { clearGrowth(growth); });
        clearGrowth(m_fringe);
        if (!m_bodySkin.isNull()) {
            m_renderer.removeSkin(m_bodySkin);
        }
        for (Look* look : {&m_skinLook, &m_eyeLook}) {
            clearLook(*look);
        }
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

    /// The share of the head's strands that is drawn. From afar, where a strand is thinner than a pixel and only some
    /// would be drawn, only those are.
    [[nodiscard]] float strandShare(const ModelDetail& detail) const {
        const float covered = m_scalp.m_width * HAIR_BUNDLE * pixelsOf(detail) / std::sqrt(detail.m_hair);
        return detail.m_hair * std::clamp(covered * SPARE_STRANDS, FEWEST_STRANDS, 1.0f);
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

    [[nodiscard]] const ClothStyle* clothOf(Slot slot, const CharacterRecipe& recipe) const {
        const ClothStyle* style = nullptr;
        switch (slot) {
            case Slot::TOP:
                style = &TOPS[static_cast<std::size_t>(wornTop(recipe))];
                break;
            case Slot::BOTTOM:
                style = &BOTTOMS[static_cast<std::size_t>(wornBottom(recipe))];
                break;
            case Slot::SHOES:
                style = &SHOES[static_cast<std::size_t>(recipe.m_footwear)];
                break;
            case Slot::TEETH:
                style = &TEETH;
                break;
            case Slot::COUNT:
                break;
        }
        return style == nullptr || style->m_name.empty() ? nullptr : style;
    }

    /// Notes that the garment `name` is wanted.
    void keepGarment(const std::string& name) {
        std::erase(m_garmentsKept, name);
        m_garmentsKept.push_back(name);
    }

    /// Lets go of the garments that have not been wanted for longest when there are too many. Those worn must have been
    /// noted last.
    void dropGarments() {
        while (m_garmentsKept.size() > std::max(m_quality.m_garments, SLOTS)) {
            const std::string oldest = m_garmentsKept.front();
            m_garmentsKept.erase(m_garmentsKept.begin());
            clearLook(m_wardrobe[oldest].m_look);
            m_wardrobe.erase(oldest);
            const std::string stem = std::string(GARMENT_DIRECTORY) + oldest;
            std::erase_if(m_given, [&](const std::string& name) {
                return name.starts_with(stem) && (name[stem.size()] == '.' || name[stem.size()] == '_');
            });
        }
    }

    bool addGarmentFile(std::string_view name, const std::vector<std::byte>& bytes) {
        const std::string_view file = name.substr(GARMENT_DIRECTORY.size());
        const auto ending =
            std::ranges::find_if(GARMENT_ENDINGS, [&](std::string_view end) { return file.ends_with(end); });
        if (ending == GARMENT_ENDINGS.end()) {
            return false;
        }
        const std::string garment(file.substr(0, file.size() - ending->size()));
        keepGarment(garment);
        Wardrobe& worn = m_wardrobe[garment];
        if (*ending == SHAPE_ENDING) {
            const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(bytes);
            worn.m_garment = arrays == nullptr
                                 ? nullptr
                                 : Garment::create(*arrays, m_body.m_cage.size(), m_space.surface().surfaceSize());
            return worn.m_garment != nullptr;
        }
        std::optional<ColourImage> image = decodeImage(bytes, m_quality.m_pictureTexels, *ending == DIFFUSE_ENDING);
        if (!image.has_value()) {
            return false;
        }
        const auto uploaded = [&](GpuTexture::Kind kind, GpuTexture::Levels levels) {
            return GpuTexture::create(m_renderer.device(), file, *image, kind, levels);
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
        (*ending == SHADE_ENDING ? worn.m_shade : worn.m_zones) = std::move(image);
        return !worn.m_shade.has_value() || !worn.m_zones.has_value() || cutOut(worn);
    }

    /// Puts the light and dark of a garment and its zones together into one texture.
    bool cutOut(Wardrobe& worn) {
        ColourImage cut = std::move(*worn.m_zones);
        const ColourImage shade = std::move(*worn.m_shade);
        worn.m_zones.reset();
        worn.m_shade.reset();
        if (cut.m_texels.size() != shade.m_texels.size()) {
            JUNK_LOG_ERROR(TAG, "cutOutFailed: reason=size");
            return false;
        }
        for (std::size_t at = 0; at + 3 < cut.m_texels.size(); at += 4) {
            cut.m_texels[at + 3] = shade.m_texels[at];
        }
        worn.m_cut =
            GpuTexture::create(m_renderer.device(), "cut", cut, GpuTexture::Kind::VALUES, GpuTexture::Levels::FIRST);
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

    bool prepareCloth(std::size_t slot, const ClothStyle& style, Wardrobe& worn) {
        Dyed* const dyed = style.m_isDesigned && slot < m_dyed.size() ? &m_dyed[slot] : nullptr;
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
            finish(worn, style.m_cloth, style.m_name == TEETH.m_name ? m_mouthDarkness : 0.0f);
        }
        return true;
    }

    /// Makes the cloth of `worn` look like `cloth`.
    static void finish(Wardrobe& worn, const FabricLook& cloth, float darkness) {
        const float tiles = worn.m_garment->panels().m_side / cloth.m_tileMetres;
        set(worn.m_look, "weave", Vec4{cloth.m_roughness, cloth.m_fibres, tiles, cloth.m_depth});
        set(worn.m_look, "finish", Vec4{cloth.m_reflectance, darkness, FOLD_STRENGTH, cloth.m_fading});
        upload(worn.m_look);
    }

    /// Paints the clothes after their designs, those that have changed.
    bool dye(const CharacterRecipe& recipe) {
        bool painted = true;
        for (const Slot slot : DESIGNED) {
            const ClothStyle* style = clothOf(slot, recipe);
            Dyed& dyed = m_dyed[static_cast<std::size_t>(slot)];
            const GarmentDesign& design = designOf(slot, recipe);
            if (style == nullptr) {
                dyed.m_design.reset();
                continue;
            }
            if (dyed.m_garment == style->m_name && dyed.m_design.has_value() && samePaint(*dyed.m_design, design)) {
                continue;
            }
            Wardrobe& worn = m_wardrobe[std::string(style->m_name)];
            if (dyed.m_fabric != design.m_fabric) {
                painted = dyed.m_weave->write(weaveLevels(design.m_fabric)) && painted;
                dyed.m_fabric = design.m_fabric;
            }
            finish(worn, fabricLook(design.m_fabric), 0.0f);
            painted = paintCloth(dyed, worn, design) && painted;
            dyed.m_garment = style->m_name;
            dyed.m_design = design;
        }
        dropPictures(recipe);
        return painted;
    }

    bool paintCloth(const Dyed& dyed, const Wardrobe& worn, const GarmentDesign& design) const {
        std::array<float, GarmentDesign::PICTURES> shapes{};
        std::array<Rhi::TextureViewHandle, GarmentDesign::PICTURES + 2> sources{
            worn.m_cut->view(), worn.m_panels->view()};
        for (std::size_t index = 0; index < GarmentDesign::PICTURES; ++index) {
            const auto picture = m_pictures.find(pictureFile(design.m_pictures[index]));
            const bool isThere = picture != m_pictures.end() && picture->second.m_texture != nullptr;
            shapes[index] = isThere ? picture->second.m_shape : 0.0f;
            sources[index + 2] = isThere ? picture->second.m_texture->view() : m_noPicture->view();
        }
        const ClothPaint paint = paintFor(design, worn.m_garment->panels(), shapes);
        return dyed.m_canvas->paint(std::as_bytes(std::span(&paint, 1)), sources);
    }

    [[nodiscard]] static std::string pictureFile(const ClothPicture& picture) {
        return std::string(PICTURE_DIRECTORY) + std::to_string(picture.m_number);
    }

    /// The files of the pictures on the clothes of `recipe`.
    [[nodiscard]] static std::vector<std::string> picturesOf(const CharacterRecipe& recipe) {
        std::vector<std::string> files;
        for (const Slot slot : DESIGNED) {
            for (const ClothPicture& picture : designOf(slot, recipe).m_pictures) {
                if (picture.m_number != 0) {
                    files.push_back(pictureFile(picture));
                }
            }
        }
        return files;
    }

    /// Lets go of the pictures that are not on the clothes of `recipe`.
    void dropPictures(const CharacterRecipe& recipe) {
        const std::vector<std::string> worn = picturesOf(recipe);
        const auto isWorn = [&](const std::string& name) { return std::ranges::find(worn, name) != worn.end(); };
        std::erase_if(m_pictures, [&](const auto& picture) { return !isWorn(picture.first); });
        std::erase_if(
            m_given, [&](const std::string& name) { return name.starts_with(PICTURE_DIRECTORY) && !isWorn(name); });
    }

    /// The vertices of `garment` in `shape`. Each may come as much closer to what it lies on as `gaps` tells, and lies
    /// as deep under other clothes as `covers` tells.
    [[nodiscard]] std::vector<std::byte> clothVertices(
        const Garment& garment,
        const SurfaceShape& shape,
        std::span<const float> gaps,
        std::span<const float> covers) const {
        const RefinedSurface& surface = garment.surface();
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
                    share(gaps[source] / ClothLayers::NEAR),
                    share(std::max(covers[source], garment.depths()[source])),
                    share(nodes.m_isSleeve ? 1.0f : 0.0f)}};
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

    /// Lets the clothes swing on by `seconds` in the wind `wind`.
    void sway(float seconds, std::span<const Transform> moved, const Vec3& wind) {
        for (std::size_t slot = 0; slot < SLOTS; ++slot) {
            ClothMotion& motion = m_sway[slot];
            if (m_shownCloth[slot] == nullptr || motion.size() == 0) {
                continue;
            }
            std::vector<ClothLimb> thighs = m_thighs[slot];
            for (std::size_t side = 0; side < thighs.size(); ++side) {
                thighs[side].m_from = transformPoint(moved[m_hipJoints[side]], thighs[side].m_from);
                thighs[side].m_to = transformPoint(moved[m_kneeJoints[side]], thighs[side].m_to);
            }
            motion.advance(seconds, moved, wind, thighs);
            GpuTable& table = *m_wardrobe[std::string(m_shownCloth[slot]->m_name)].m_sway;
            const std::size_t columns = table.width();
            std::vector<HalfTexel> texels(columns * SWAY_ROWS);
            const auto put = [&](std::size_t row, std::size_t column, const Vec3& value, float last) {
                texels[row * columns + column] = {halfOf(value.x), halfOf(value.y), halfOf(value.z), halfOf(last)};
            };
            for (std::size_t node = 0; node < motion.size(); ++node) {
                put(0, node, motion.swung(node), 0.0f);
                put(1, node, motion.leant(node), 0.0f);
            }
            const Vec3 lift{0.0f, m_lift, 0.0f};
            for (std::size_t side = 0; side < thighs.size(); ++side) {
                const ClothLimb& resting = m_thighs[slot][side];
                const std::size_t column = side * LIMB_TEXELS;
                put(2, column, thighs[side].m_from + lift, resting.m_fromRadius);
                put(2, column + 1, thighs[side].m_to + lift, resting.m_toRadius);
                put(2, column + THIGHS * LIMB_TEXELS, resting.m_from, resting.m_fromRadius);
                put(2, column + THIGHS * LIMB_TEXELS + 1, resting.m_to, resting.m_toRadius);
            }
            table.write(texels);
        }
    }

    /// Lets the muscles contract and shake on by `seconds`.
    void flex(float seconds, std::span<const Transform> moved, std::span<const float> efforts) {
        m_muscles->advance(seconds, moved, efforts);
        const std::size_t count = m_muscles->size();
        std::vector<HalfTexel> texels(count * MUSCLE_ROWS);
        for (std::size_t muscle = 0; muscle < count; ++muscle) {
            const Vec3 behind = m_muscles->behind(muscle);
            texels[muscle] = {
                halfOf(behind.x), halfOf(behind.y), halfOf(behind.z), halfOf(m_muscles->swelling(muscle))};
            texels[count + muscle] = {halfOf(m_muscles->bunching(muscle)), halfOf(m_muscles->tension(muscle)), 0, 0};
        }
        m_flexing->write(texels);
    }

    /// Fills the veins as the body works. The heart is at the height `heart` in the world.
    void fillVeins(float heart) {
        set(m_skinLook,
            "veins",
            Vec4{m_veinFilling + m_veinSwelling * m_muscles->exertion(), m_veinSwelling, heart, m_veinTint});
        upload(m_skinLook);
    }

    /// The thighs, as thick as `layers`.
    [[nodiscard]] std::vector<ClothLimb> thighsOf(const ClothLayers& layers) const {
        std::vector<ClothLimb> thighs;
        for (std::size_t side = 0; side < THIGHS; ++side) {
            thighs.push_back(layers.limb(m_body.m_joints[m_hipJoints[side]], m_body.m_joints[m_kneeJoints[side]]));
        }
        return thighs;
    }

    /// Stands the character on the soles of `surface`.
    void standOn(const SurfaceShape& surface) {
        m_soles = solesOf(surface.m_positions, {m_body.m_joints[m_footJoints[0]], m_body.m_joints[m_footJoints[1]]});
        m_lift = -m_soles.ground();
    }

    bool dress(const CharacterRecipe& recipe) {
        const bool overTrousers = clothOf(Slot::TOP, recipe) != nullptr;
        std::vector<bool> covered(m_space.surface().surfaceSize());
        std::vector<bool> leftOut = covered;
        m_under = covered;
        m_worn.clear();
        standOn(m_body.m_surface);
        ClothLayers layers;
        layers.add(m_body.m_surface);
        std::vector<ClothLimb> thighs = thighsOf(layers);
        WornBottom bottom;
        WornShoes shoes;
        std::vector<bool> underTop = skinUnder(clothOf(Slot::TOP, recipe));
        const std::vector<float> behindTop = behindTopOver(underTop);
        m_behindTrousers = behindTrousers(behindTop, skinUnder(clothOf(Slot::BOTTOM, recipe)));
        for (const std::size_t slot : DRESSING_ORDER) {
            const ClothStyle* style = clothOf(static_cast<Slot>(slot), recipe);
            if (style == nullptr) {
                clearPiece(m_clothes[slot]);
                m_shownCloth[slot] = nullptr;
                m_sway[slot] = {};
                continue;
            }
            keepGarment(std::string(style->m_name));
            Wardrobe& worn = m_wardrobe[std::string(style->m_name)];
            if (!prepareCloth(slot, *style, worn)) {
                return false;
            }
            if (static_cast<Slot>(slot) == Slot::TEETH) {
                const Garment& teeth = *worn.m_garment;
                const std::vector<float> none(teeth.surface().surfaceSize());
                if (!placeCloth(slot, *style, clothVertices(teeth, teeth.shape(m_body, {}), none, none))) {
                    return false;
                }
                continue;
            }
            GarmentFit fit{.m_least = 0.0022f};
            if (static_cast<Slot>(slot) == Slot::TOP) {
                fit = {.m_least = 0.0035f, .m_leastAtWaist = 0.0125f};
            } else if (static_cast<Slot>(slot) == Slot::BOTTOM && overTrousers) {
                fit.m_mostAtWaist = 0.0065f;
            }
            const GarmentDesign& design = designOf(static_cast<Slot>(slot), recipe);
            const FabricLook& cloth = style->m_isDesigned ? fabricLook(design.m_fabric) : style->m_cloth;
            fit.m_looseness = style->m_isDesigned ? design.m_looseness : 0.0f;
            SurfaceShape shape = worn.m_garment->shape(m_body, fit);
            const float clearance = CLOTH_CLEARANCE[slot];
            const std::vector<ClothLayers::Footing> footings =
                static_cast<Slot>(slot) == Slot::SHOES
                    ? std::vector<ClothLayers::Footing>(shape.m_positions.size())
                    : layers.clear(shape, worn.m_garment->surface().corners(), clearance);
            std::vector<float> gaps(footings.size());
            std::ranges::transform(footings, gaps.begin(), [&](const ClothLayers::Footing& footing) {
                return (footing.m_height - clearance) * worn.m_garment->inwardShare();
            });
            if (static_cast<Slot>(slot) == Slot::BOTTOM) {
                bottom = {.m_garment = worn.m_garment.get(), .m_footings = footings};
            }
            worn.m_garment->surface().shade(shape);
            m_thighs[slot].clear();
            if (worn.m_garment->hangsOverLegs()) {
                for (ClothLimb& thigh : thighs) {
                    thigh.m_fromRadius += THIGH_CLEARANCE;
                    thigh.m_toRadius += THIGH_CLEARANCE;
                }
                m_thighs[slot] = thighs;
            }
            m_sway[slot] = swayOf(*worn.m_garment, shape, gaps, m_thighs[slot], cloth.m_feel);
            if (static_cast<Slot>(slot) == Slot::BOTTOM || static_cast<Slot>(slot) == Slot::TOP) {
                m_worn.push_back(
                    {.m_positions = shape.m_positions,
                     .m_influences = worn.m_garment->surface().influences(),
                     .m_firmness = static_cast<Slot>(slot) == Slot::TOP ? TOP_FIRMNESS : 1.0f});
            }
            if (static_cast<Slot>(slot) == Slot::BOTTOM) {
                layers.add(shape);
                tuckShoes(shoes, shape);
            }
            if (static_cast<Slot>(slot) == Slot::BOTTOM && !worn.m_garment->hangsOverLegs()) {
                thighs = thighsOf(layers);
            }
            std::vector<bool> covers(covered.size());
            for (std::size_t vertex = 0; vertex < covered.size(); ++vertex) {
                covers[vertex] = worn.m_garment->covers(vertex);
                covered[vertex] = covered[vertex] || covers[vertex];
                m_under[vertex] = m_under[vertex] || worn.m_garment->liesOver(vertex);
            }
            m_skinRings.shrink(covers, static_cast<Slot>(slot) == Slot::TOP ? HEM_RINGS : BARE_RINGS);
            for (std::size_t vertex = 0; vertex < covers.size(); ++vertex) {
                leftOut[vertex] = leftOut[vertex] || covers[vertex];
            }
            if (static_cast<Slot>(slot) == Slot::SHOES) {
                standOn(shape);
                layers.add(withoutLoosePieces(*worn.m_garment, shape));
                shoes = {
                    .m_style = style,
                    .m_shape = std::move(shape),
                    .m_covers = std::vector<float>(footings.size()),
                    .m_isTucked = std::vector<bool>(footings.size(), false)};
                continue;
            }
            const std::vector<float> behind = static_cast<Slot>(slot) == Slot::BOTTOM
                                                  ? under(footings, behindTop)
                                                  : std::vector<float>(footings.size());
            if (!placeCloth(slot, *style, clothVertices(*worn.m_garment, shape, gaps, behind))) {
                return false;
            }
        }
        dropGarments();
        m_shoulders->dress(m_body, covered, m_worn);
        m_skinRings.shrink(underTop, HEM_RINGS);
        return tuckSkin() && leaveOut(m_bodyPiece, m_space.surface(), leftOut) && hideUnderTop(bottom, underTop) &&
               placeShoes(shoes);
    }

    /// Shows `vertices` as the cloth of `slot`, in the style `style`.
    bool placeCloth(std::size_t slot, const ClothStyle& style, std::span<const std::byte> vertices) {
        if (m_shownCloth[slot] == &style && m_clothes[slot].m_mesh != nullptr) {
            return m_clothes[slot].m_mesh->writeVertices(vertices) && wearSkin(m_clothes[slot]);
        }
        const Wardrobe& worn = m_wardrobe[std::string(style.m_name)];
        if (!placePiece(
                m_clothes[slot],
                GpuMesh::create(
                    m_renderer,
                    style.m_name,
                    clothLayout(),
                    vertices,
                    worn.m_garment->surface().levels(),
                    castingParts(worn.m_look)),
                Render::Skin{m_bodySkin, m_joints},
                {})) {
            return false;
        }
        m_shownCloth[slot] = &style;
        return true;
    }

    bool placeShoes(const WornShoes& shoes) {
        if (shoes.m_style == nullptr) {
            return true;
        }
        const auto slot = static_cast<std::size_t>(Slot::SHOES);
        const Garment& garment = *m_wardrobe[std::string(shoes.m_style->m_name)].m_garment;
        const std::vector<float> gaps(shoes.m_covers.size());
        return placeCloth(slot, *shoes.m_style, clothVertices(garment, shoes.m_shape, gaps, shoes.m_covers)) &&
               leaveOut(m_clothes[slot], garment.surface(), shoes.m_isTucked);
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
    void tuckShoes(WornShoes& shoes, const SurfaceShape& trousers) const {
        if (shoes.m_style == nullptr) {
            return;
        }
        const Hems hems(trousers.m_positions, {m_body.m_joints[m_footJoints[0]], m_body.m_joints[m_footJoints[1]]});
        const std::span<const std::uint8_t> pieces =
            m_wardrobe.at(std::string(shoes.m_style->m_name)).m_garment->loosePieces();
        std::array<bool, std::numeric_limits<std::uint8_t>::max() + 1> isTucked{};
        for (std::size_t vertex = 0; vertex < pieces.size(); ++vertex) {
            const Vec3& point = shoes.m_shape.m_positions[vertex];
            shoes.m_covers[vertex] = hems.cover(point, COVER_REACH);
            isTucked[pieces[vertex]] = isTucked[pieces[vertex]] || hems.hides(point);
        }
        isTucked[0] = false;
        for (std::size_t vertex = 0; vertex < pieces.size(); ++vertex) {
            shoes.m_isTucked[vertex] = isTucked[pieces[vertex]];
        }
    }

    /// Which skin lies under the clothing `style`; none when it is `nullptr`.
    [[nodiscard]] std::vector<bool> skinUnder(const ClothStyle* style) const {
        std::vector<bool> under(m_space.surface().surfaceSize(), false);
        if (style != nullptr) {
            const Garment& garment = *m_wardrobe.at(std::string(style->m_name)).m_garment;
            for (std::size_t vertex = 0; vertex < under.size(); ++vertex) {
                under[vertex] = garment.liesOver(vertex);
            }
        }
        return under;
    }

    /// Which of the cloth that lies over `footings` lies over skin that is `covered`.
    [[nodiscard]] static std::vector<bool> liesUnder(
        std::span<const ClothLayers::Footing> footings,
        const std::vector<bool>& covered) {
        std::vector<bool> under(footings.size());
        for (std::size_t vertex = 0; vertex < under.size(); ++vertex) {
            const std::size_t point = footings[vertex].m_point.value_or(covered.size());
            under[vertex] = point < covered.size() && covered[point];
        }
        return under;
    }

    /// How far behind their place trousers are drawn over each point of the skin, under a top that lies over the skin
    /// `underTop`: not at all at the top's hem and outside, and the furthest where the trousers are left out.
    [[nodiscard]] std::vector<float> behindTopOver(const std::vector<bool>& underTop) const {
        std::vector<float> behind = m_skinRings.depths(underTop, HEM_RINGS);
        std::ranges::transform(behind, behind.begin(), [](float depth) { return depth * TROUSERS_BEHIND; });
        return behind;
    }

    /// How much further behind its place than elsewhere the skin is drawn for it to stay behind trousers, which lie
    /// over the skin `underTrousers` and are drawn `behindTop` themselves. Fades out above them.
    [[nodiscard]] std::vector<float> behindTrousers(
        const std::vector<float>& behindTop,
        std::vector<bool> underTrousers) const {
        grow(underTrousers, HEM_RINGS);
        std::vector<float> behind = m_skinRings.depths(underTrousers, HEM_RINGS);
        std::ranges::transform(behind, behindTop, behind.begin(), std::multiplies{});
        return behind;
    }

    /// Adds the next `rings` rings of skin around it to `chosen`.
    void grow(std::vector<bool>& chosen, int rings) const {
        chosen.flip();
        m_skinRings.shrink(chosen, rings);
        chosen.flip();
    }

    /// Each vertex of the cloth over `footings` takes its value from `values`, those of the skin; 0 where it lies over
    /// none.
    [[nodiscard]] static std::vector<float> under(
        std::span<const ClothLayers::Footing> footings,
        const std::vector<float>& values) {
        std::vector<float> taken(footings.size());
        std::ranges::transform(footings, taken.begin(), [&](const ClothLayers::Footing& footing) {
            const std::size_t point = footing.m_point.value_or(values.size());
            return point < values.size() ? values[point] : 0.0f;
        });
        return taken;
    }

    /// Leaves out the cloth of `bottom` over the skin `underTop`, which could show through the top where both swing.
    bool hideUnderTop(const WornBottom& bottom, const std::vector<bool>& underTop) {
        Piece& piece = m_clothes[static_cast<std::size_t>(Slot::BOTTOM)];
        if (bottom.m_garment == nullptr || piece.m_mesh == nullptr) {
            return true;
        }
        return leaveOut(piece, bottom.m_garment->surface(), liesUnder(bottom.m_footings, underTop));
    }

    /// Draws the skin under the clothes in and stills its muscles, so it does not show through them where they lie
    /// close.
    bool tuckSkin() {
        const std::vector<float> depths = m_skinRings.depths(m_under, TUCK_RINGS);
        const std::span<const std::uint32_t> sources = m_space.surface().sources();
        std::vector<bool> covered = m_under;
        grow(covered, EDGE_RINGS);
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const Vec3 skin = m_body.m_surface.m_positions[sources[at]];
            const Vec3 normal = m_body.m_surface.m_normals[sources[at]];
            const float behind = covered[sources[at]] ? SKIN_BEHIND + m_behindTrousers[sources[at]] : 0.0f;
            m_bodyVertices[at].m_position = skin - normal * (TUCK * depths[sources[at]]);
            m_bodyVertices[at].m_muscle[0] = m_renderMuscles[at];
            m_bodyVertices[at].m_muscle[1] = share(behind);
        }
        return m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices)));
    }

    /// Draws `piece` without the triangles of `surface` that lie between `hidden` vertices.
    static bool leaveOut(Piece& piece, const RefinedSurface& surface, const std::vector<bool>& hidden) {
        const std::vector<std::vector<std::uint32_t>> levels = surface.levels();
        bool written = true;
        for (std::size_t level = 0; level < levels.size(); ++level) {
            std::vector<std::uint32_t> shown;
            shown.reserve(levels[level].size());
            for (std::size_t corner = 0; corner < levels[level].size(); corner += 3) {
                const std::span<const std::uint32_t> triangle = std::span(levels[level]).subspan(corner, 3);
                if (!std::ranges::all_of(triangle, [&](std::uint32_t at) { return hidden[surface.sources()[at]]; })) {
                    shown.insert(shown.end(), triangle.begin(), triangle.end());
                }
            }
            written = piece.m_mesh->writeIndices(level, shown) && written;
        }
        return written;
    }

    /// Moves `piece` with the body's current skin.
    bool wearSkin(Piece& piece) {
        return piece.m_entity.isNull() || m_scene.setComponent(piece.m_entity, Render::Skin{m_bodySkin, m_joints});
    }

    bool shapeBody(const CharacterRecipe& recipe) {
        m_body = m_space.shape(recipe);
        m_muscles->shape(m_body, recipe.m_muscle);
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
            if (!placePiece(
                    m_bodyPiece,
                    GpuMesh::create(
                        m_renderer,
                        "body",
                        skinLayout(),
                        std::as_bytes(std::span(m_bodyVertices)),
                        surface.levels(),
                        castingParts(m_skinLook)),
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
        if (!before.isNull()) {
            m_renderer.removeSkin(before);
        }
        return eyesPlaced;
    }

    bool shapeEyes() {
        const EyeMesh eyes = buildEyes(
            m_body.m_eyes,
            {static_cast<std::uint8_t>(m_eyeJoints[0]), static_cast<std::uint8_t>(m_eyeJoints[1])},
            static_cast<std::uint8_t>(m_headJoint));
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
                occlusion[source], m_space.thinness()[source], m_space.curvature()[source], m_blush[source]};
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
        m_headSpace->fit(m_body, m_scale, clothing(recipe));
    }

    /// The hair of the head as `recipe` wears it.
    [[nodiscard]] WornHair combed(const CharacterRecipe& recipe) const {
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        if (style == m_hairdos.end()) {
            return {};
        }
        return style->second->wear(
            *m_headSpace,
            m_follicles->roots(HairGroup::SCALP, m_body),
            recipe,
            m_detail.m_hair < ALL_POINTS_FROM ? FEWER_POINTS : 1.0f);
    }

    /// Works out how `hair`, combed for `recipe`, is shaded and drawn.
    [[nodiscard]] LaidHair laidOut(const CharacterRecipe& recipe, WornHair hair) const {
        LaidHair laid{.m_hair = std::move(hair)};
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
        const float tip = recipe.m_hairStyle == HairStyle::BUZZ ? 0.8f : 0.30f;
        const bool placed = hang(hair.m_hair.m_guides, styling.m_stiffness) &&
                            placeGrowth(
                                m_scalp,
                                hair.m_strands,
                                {.m_root = SCALP_ROOT_WIDTH, .m_tip = tip},
                                static_cast<float>(m_headJoint),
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

    /// Puts the hair worn on the head as it is now, until hair combed for that head replaces it.
    void carryHair() {
        const Vec3 centre = headMiddle();
        m_motion.carry(centre - m_wornAround);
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
        const auto teeth = m_wardrobe.find(std::string(TEETH.m_name));
        if (dark == m_mouthDarkness || teeth == m_wardrobe.end()) {
            return;
        }
        m_mouthDarkness = dark;
        finish(teeth->second, TEETH.m_cloth, dark);
    }

    /// Works out how far the shoulders reach now that the joints have `moved`, for the hair that lies on them.
    void poseShoulders(std::span<const Transform> moved) {
        m_shoulders->pose(moved);
        const std::span<const float> reaches = m_shoulders->reaches();
        for (std::size_t at = 0; at < m_shoulderTexels.size(); ++at) {
            const std::size_t row = at / (ShoulderMap::AROUND + 1);
            const std::size_t column = at % (ShoulderMap::AROUND + 1) % ShoulderMap::AROUND;
            m_shoulderTexels[at] = {halfOf(reaches[row * ShoulderMap::AROUND + column]), 0, 0, 0};
        }
        m_shoulderReaches->write(m_shoulderTexels);
        const Vec3 centre = m_shoulders->centre() + Vec3{0.0f, m_lift, 0.0f};
        for (Look* look : {&m_scalp.m_look, &m_scalp.m_caster, &m_short[BEARD].m_look, &m_short[BEARD].m_caster}) {
            set(*look, "chest", Vec4::fromVec3(centre, OFF_THE_SHOULDERS));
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
        m_motion = {};
        m_swingTexels.clear();
        if (guides.m_points.empty()) {
            return true;
        }
        std::vector<float> gaps;
        for (const Vec3& point : guides.m_points) {
            gaps.push_back(std::min(HAIR_GAP, m_headSpace->at(point).m_distance));
        }
        m_motion =
            HairMotion(guides.m_points, skullHolds(guides.m_points), std::move(gaps), guides.m_perGuide, stiffness);
        m_settles = true;
        m_swingTexels.resize(guides.m_points.size());
        const auto rows = static_cast<std::uint32_t>(guides.m_points.size() / guides.m_perGuide);
        if (m_swing == nullptr || m_swing->height() != rows || m_swing->width() != guides.m_perGuide) {
            clearGrowth(m_scalp);
            m_swing = GpuTable::create(m_renderer.device(), "swing", guides.m_perGuide, rows);
        }
        return m_swing != nullptr;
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
            set(*look,
                "swing",
                Vec4{
                    swings ? static_cast<float>(m_swing->height()) : 0.0f,
                    swings ? static_cast<float>(m_swing->width()) : 1.0f,
                    taper.m_tip,
                    joint >= 0.0f ? HAIRS_IN_STRAND : 1.0f});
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
            .m_doubleSided = true};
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

    /// Grows the hair of `SHORT_GROUPS[index]` as `recipe` wears it.
    bool growShort(std::size_t index, const CharacterRecipe& recipe) {
        const HairGroup group = SHORT_GROUPS[index];
        const bool isBeard = index == BEARD;
        const std::vector<HairRoot> roots = m_follicles->roots(group, m_body);
        const float size = group == HairGroup::BODY ? tall() : m_scale;
        const HeadSpace* skin = group == HairGroup::BODY ? nullptr : m_headSpace.get();
        const Strands strands = growShortHair(group, roots, skin, recipe, size, m_under);
        m_short[index].m_width = strands.m_width;
        const StrandTaper taper = isBeard && recipe.m_beardStyle == BeardStyle::STUBBLE
                                      ? StrandTaper{.m_root = 1.0f, .m_tip = 0.8f}
                                      : StrandTaper{.m_root = 0.9f, .m_tip = 0.12f};
        const StrandSheet sheet =
            layOutShort(strands, roots, m_space.surface().influences(), isBeard ? HairShade(strands) : HairShade{});
        return placeGrowth(m_short[index], sheet, taper, -1.0f, {}, isBeard);
    }

    void colourHair(const CharacterRecipe& recipe) {
        const Vec3 colour = hairColour(recipe.m_hairDarkness, recipe.m_hairRedness);
        const Vec3 tip = hairColour(recipe.m_hairDarkness * 0.90f, recipe.m_hairRedness);
        const Vec4 grey = Vec4::fromVec3(GREY_HAIR, recipe.m_greying);
        const float thicker = 1.0f / std::sqrt(m_detail.m_hair);
        const float bundled = HAIR_BUNDLE * m_detail.m_hair / strandShare(m_detail);
        const auto paint = [&](Look& look,
                               const Vec3& root,
                               const Vec3& end,
                               float width,
                               float roughness,
                               float shine,
                               float bundle = 1.6f) {
            set(look, "root", Vec4::fromVec3(root, roughness));
            set(look, "tip", Vec4::fromVec3(end, shine));
            set(look, "grey", grey);
            set(look, "shape", Vec4{width, m_detail.m_pixelsPerMetre, 0.40f, bundle});
            upload(look);
        };
        paint(m_scalp.m_look, colour * 0.86f, tip, m_scalp.m_width * thicker, m_scalpRoughness, 0.42f, bundled);
        paint(m_scalp.m_caster, colour, tip, m_scalp.m_width * thicker, 0.4f, 1.0f, CASTER_WIDTH / m_scalp.m_width);
        paint(m_fringe.m_look, colour * 0.86f, tip, m_fringe.m_width, 0.5f, 0.2f, 1.9f);
        const Vec3 brow =
            hairColour(std::clamp(recipe.m_hairDarkness * 0.85f + 0.09f, 0.0f, 0.93f), recipe.m_hairRedness * 0.7f);
        const Vec3 lash = hairColour(std::clamp(recipe.m_hairDarkness * 0.5f + 0.49f, 0.0f, 0.985f), 0.2f);
        const Vec3 beard =
            hairColour(recipe.m_hairDarkness * 0.96f, std::min(recipe.m_hairRedness * 1.25f + 0.05f, 1.0f));
        paint(m_short[0].m_look, brow, brow, m_short[0].m_width, 0.45f, 0.35f);
        paint(m_short[1].m_look, lash, lash, m_short[1].m_width, 0.45f, 0.4f, 1.5f);
        paint(m_short[BEARD].m_look, beard, beard, m_short[BEARD].m_width, 0.42f, 0.22f);
        paint(m_short[3].m_look, colour, colour, m_short[3].m_width, 0.45f, 0.5f, BODY_HAIR_BUNDLE);
        paint(m_short[BEARD].m_caster, beard, beard, m_short[BEARD].m_width, 0.4f, 0.7f, 6.0f);
    }

    /// Where the map of the skin in the file `name` belongs, or `nullptr` when that is no such map.
    [[nodiscard]] std::unique_ptr<GpuTexture>* skinMap(std::string_view name) {
        if (name == SURFACE_FILE) {
            return &m_surfaceTexture;
        }
        if (name == PORE_FILE) {
            return &m_poreTexture;
        }
        return name == MUSCLE_FILE ? &m_definitionTexture : nullptr;
    }

    /// Where the image in the file `name`, which skin or veins are painted from, belongs, or `nullptr` when that is no
    /// such image.
    [[nodiscard]] std::unique_ptr<GpuTexture>* paintSource(std::string_view name) {
        if (const auto image = std::ranges::find(SKIN_IMAGES, name); image != SKIN_IMAGES.end()) {
            return &m_skin.m_sources[static_cast<std::size_t>(image - SKIN_IMAGES.begin())];
        }
        const auto image = std::ranges::find(VEIN_IMAGES, name);
        return image != VEIN_IMAGES.end() ? &m_veins.m_sources[static_cast<std::size_t>(image - VEIN_IMAGES.begin())]
                                          : nullptr;
    }

    void colourSkin(const CharacterRecipe& recipe) {
        const Vec3 pigment = skinPigment(recipe.m_skinTone);
        const float old = std::clamp((recipe.m_ageYears - 32.0f) / 48.0f, 0.0f, 1.0f);
        const float dark = std::clamp(
            recipe.m_african / std::max(recipe.m_african + recipe.m_asian + recipe.m_caucasian, 1.0e-3f) * 0.8f +
                recipe.m_skinTone * 0.4f,
            0.0f,
            1.0f);
        set(m_skinLook, "pigment", Vec4::fromVec3(pigment, 1.0f - 0.65f * dark));
        const Vec3 lips = Vec3{0.42f, 0.155f, 0.130f} * (1.0f - dark) + Vec3{0.185f, 0.075f, 0.062f} * dark;
        set(m_skinLook, "lips", Vec4::fromVec3(lips, 0.42f + 0.18f * recipe.m_gender));
        set(m_skinLook,
            "relief",
            Vec4{
                0.62f * std::pow(old, 1.4f) * recipe.m_wrinkles,
                0.55f + 0.25f * old - 0.18f * recipe.m_gender,
                0.07f,
                recipe.m_flush * (1.0f - 0.55f * dark)});
        set(m_skinLook, "surface", Vec4{0.50f - 0.05f * dark, 0.22f, 1.0f, 1.0f});
        const float texel = 1.0f / static_cast<float>(m_quality.m_skinTexels);
        set(m_skinLook, "scale", Vec4{texel, texel, 26.0f, muscleDefinition(recipe)});
        m_veinFilling = veinFilling(recipe);
        m_veinSwelling = veinSwelling(recipe);
        m_veinTint = 1.0f - 0.85f * dark;
        upload(m_skinLook);
    }

    void colourEyes(const CharacterRecipe& recipe) {
        const Vec3 iris = linearColour(recipe.m_eyeColour);
        m_eyeAge = std::clamp((recipe.m_ageYears - 30.0f) / 60.0f, 0.0f, 1.0f);
        set(m_eyeLook, "iris", Vec4::fromVec3(iris * 0.62f + Vec3{0.026f, 0.012f, 0.005f}, 0.36f - 0.07f * m_eyeAge));
        upload(m_eyeLook);
    }

    bool paintSkin(const CharacterRecipe& recipe) {
        const Stopwatch watch;
        const Vec3 pigmented = hairColour(recipe.m_hairDarkness, recipe.m_hairRedness);
        const Vec3 hair = (pigmented + (GREY_HAIR - pigmented) * recipe.m_greying) * ROOT_SHADE;
        const bool painted = m_skin.paint(paintFor(recipe, *m_skinDetails, hair));
        m_timings.m_skin = watch.milliseconds();
        return painted;
    }

    bool paintVeins(const CharacterRecipe& recipe) {
        return m_veins.paint(m_veinNetwork->of(recipe));
    }

    bool createLooks() {
        const Rhi::TextureViewHandle scattering = m_renderer.materialDefaults().skinScatteringLookup();
        m_flexing = GpuTable::create(
            m_renderer.device(), "muscles", static_cast<std::uint32_t>(m_muscles->size()), MUSCLE_ROWS);
        if (m_flexing == nullptr || !m_flexing->write(std::vector<HalfTexel>(m_muscles->size() * MUSCLE_ROWS))) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"muscleTexture", m_flexing->view()},
            Render::MaterialTexture{"albedoTexture", m_skin.m_canvas->view()},
            Render::MaterialTexture{"surfaceTexture", m_surfaceTexture->view()},
            Render::MaterialTexture{"poreTexture", m_poreTexture->view()},
            Render::MaterialTexture{"definitionTexture", m_definitionTexture->view()},
            Render::MaterialTexture{"veinTexture", m_veins.m_canvas->view()},
            Render::MaterialTexture{"skinScatteringLookup", scattering}};
        const std::array samplers{
            Render::MaterialSampler{"albedoSampler", m_clamping},
            Render::MaterialSampler{"poreSampler", m_wrapping},
            Render::MaterialSampler{"lookupSampler", m_clamping}};
        const Render::MaterialOptions seen{.m_use = Render::SurfaceUse::CAMERA};
        return createLook(m_skinLook, m_quality.m_isLean ? "HumanSkinLean" : "HumanSkin", textures, samplers, seen) &&
               createShadowLook(m_skinLook, false) && createLook(m_eyeLook, "HumanEye", {}, {}, seen);
    }

    static constexpr std::array<HairGroup, 4> SHORT_GROUPS{
        HairGroup::BROW,
        HairGroup::LASH,
        HairGroup::BEARD,
        HairGroup::BODY};
    static constexpr std::size_t BEARD = 2;
    static_assert(SHORT_GROUPS[BEARD] == HairGroup::BEARD);

    ModelQuality m_quality;
    Render::ForwardRenderer& m_renderer;
    const Render::MaterialShaderLibrary& m_library;
    Render::SceneGraph& m_scene;
    const BodySpace& m_space;
    SurfaceRings m_skinRings;
    std::unique_ptr<Follicles> m_follicles;
    std::vector<std::uint8_t> m_blush;
    std::unique_ptr<MuscleMotion> m_muscles;
    std::vector<std::uint8_t> m_renderMuscles;
    std::vector<std::int16_t> m_muscleFollows;
    std::vector<std::int8_t> m_muscleWays;
    /// `veinFilling` and `veinSwelling` of the body, and how strongly its veins tint the skin.
    float m_veinFilling = 0.0f;
    float m_veinSwelling = 0.0f;
    float m_veinTint = 0.0f;
    /// How far each muscle is behind the body, and how far it swells.
    std::unique_ptr<GpuTable> m_flexing;
    std::size_t m_scalpHairs = 0;
    std::size_t m_headJoint = 0;
    std::size_t m_chestJoint = 0;
    float m_mouthDarkness = 0.0f;
    std::array<std::size_t, 2> m_eyeJoints{};

    Render::Entity m_root{};
    std::vector<Render::Entity> m_joints;
    Render::SkinHandle m_bodySkin{};
    Rhi::SamplerHandle m_wrapping{};
    Rhi::SamplerHandle m_clamping{};

    PaintedTexture<SKIN_IMAGES.size()> m_skin;
    PaintedTexture<VEIN_IMAGES.size()> m_veins;
    std::unique_ptr<CanvasBrush> m_clothBrush;
    std::array<Dyed, DESIGNED_SLOTS> m_dyed;
    std::map<std::string, Picture> m_pictures;
    /// Stand in for the weave of what is not woven, and for a picture that is not there.
    std::unique_ptr<GpuTexture> m_noWeave;
    std::unique_ptr<GpuTexture> m_noPicture;
    std::unique_ptr<VeinNetwork> m_veinNetwork;
    std::unique_ptr<SkinDetails> m_skinDetails;
    std::unique_ptr<GpuTexture> m_surfaceTexture;
    std::unique_ptr<GpuTexture> m_poreTexture;
    std::unique_ptr<GpuTexture> m_definitionTexture;
    std::map<std::string, Wardrobe> m_wardrobe;
    /// The garments of the wardrobe, the one wanted last at the end.
    std::vector<std::string> m_garmentsKept;
    std::vector<std::string> m_given;

    Look m_skinLook;
    Look m_eyeLook;

    Piece m_bodyPiece;
    Piece m_eyePiece;
    std::array<Piece, SLOTS> m_clothes;
    std::array<const ClothStyle*, SLOTS> m_shownCloth{};
    std::array<ClothMotion, SLOTS> m_sway;
    /// The thighs each garment hangs over, at rest.
    std::array<std::vector<ClothLimb>, SLOTS> m_thighs;
    std::array<std::size_t, THIGHS> m_hipJoints{};
    std::array<std::size_t, THIGHS> m_kneeJoints{};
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
    std::vector<SkinVertex> m_bodyVertices;
    /// The skin that clothes lie over.
    std::vector<bool> m_under;
    /// As `behindTrousers` tells, for each point of the skin.
    std::vector<float> m_behindTrousers;
    std::vector<WornCloth> m_worn;
    std::unique_ptr<HeadSpace> m_headSpace;
    std::unique_ptr<ShoulderMap> m_shoulders;
    /// The map of the shoulders for the shaders, with its first direction once more at the end.
    std::unique_ptr<GpuTable> m_shoulderReaches;
    std::vector<HalfTexel> m_shoulderTexels;
    std::map<HairStyle, std::unique_ptr<Hairdo>> m_hairdos;
    HairShade m_shade;
    /// The share of the light that reaches each point of the skin through the hair.
    std::vector<float> m_lightThroughHair;
    HairMotion m_motion;
    /// Where the head and the middle of the chest were when the hair was last moved on.
    Transform m_swungHead{};
    Vec3 m_swungChest{};
    /// How far the hair's guides have swung: a row per guide.
    std::unique_ptr<GpuTable> m_swing;
    std::vector<HalfTexel> m_swingTexels;
    bool m_settles = true;
    float m_scalpRoughness = 0.35f;
    float m_eyeAge = 0.0f;

    std::optional<CharacterRecipe> m_recipe;
    bool m_beardLater = false;
    bool m_combsLater = false;
    /// The head's hair, combed for the recipe but not worn yet.
    std::optional<WornHair> m_combed;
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
    const ModelQuality& quality) {
    auto state = std::make_unique<State>(renderer, library, scene, space, quality);
    state->m_follicles = Follicles::create(body, space.surface().surfaceSize());
    const std::span<const std::uint8_t> blush = body.array<std::uint8_t>("surfaceBlush");
    const std::optional<std::size_t> head = space.findJoint("head");
    const std::optional<std::size_t> chest = space.findJoint("spine01");
    const std::optional<std::size_t> left = space.findJoint("eye.L");
    const std::optional<std::size_t> right = space.findJoint("eye.R");
    const std::array hips{space.findJoint("upperleg01.L"), space.findJoint("upperleg01.R")};
    const std::array knees{space.findJoint("lowerleg01.L"), space.findJoint("lowerleg01.R")};
    const std::array feet{space.findJoint("foot.L"), space.findJoint("foot.R")};
    const auto isFound = [](const std::optional<std::size_t>& joint) { return joint.has_value(); };
    const std::span<const std::uint8_t> renderMuscles = body.array<std::uint8_t>("renderMuscles");
    const std::span<const std::int16_t> follows = body.array<std::int16_t>("renderMuscleFollows");
    const std::span<const std::int8_t> ways = body.array<std::int8_t>("renderMuscleWays");
    const std::size_t renderVertices = space.surface().sources().size();
    std::unique_ptr<MuscleMotion> muscles = MuscleMotion::create(body, space);
    if (muscles == nullptr || renderMuscles.size() != renderVertices || follows.size() != renderVertices * FOLLOWS ||
        ways.size() != renderVertices * WAYS) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=muscles");
        return nullptr;
    }
    if (state->m_follicles == nullptr || blush.size() != space.surface().surfaceSize() || !head.has_value() ||
        !chest.has_value() || !left.has_value() || !right.has_value() || !std::ranges::all_of(hips, isFound) ||
        !std::ranges::all_of(knees, isFound) || !std::ranges::all_of(feet, isFound)) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=data");
        return nullptr;
    }
    state->m_blush.assign(blush.begin(), blush.end());
    state->m_muscles = std::move(muscles);
    state->m_renderMuscles.assign(renderMuscles.begin(), renderMuscles.end());
    state->m_muscleFollows.assign(follows.begin(), follows.end());
    state->m_muscleWays.assign(ways.begin(), ways.end());
    state->m_chestJoint = *chest;
    state->m_headJoint = *head;
    state->m_eyeJoints = {*left, *right};
    state->m_hipJoints = {*hips[0], *hips[1]};
    state->m_kneeJoints = {*knees[0], *knees[1]};
    state->m_footJoints = {*feet[0], *feet[1]};
    state->m_body = space.shape({});
    state->m_scalpHairs = state->m_follicles->roots(HairGroup::SCALP, state->m_body).size();
    const bool hasCanvases = state->m_skin.create<SkinPaint>(
                                 renderer.device(),
                                 "skinCanvas",
                                 Junk::Shaders::SkinCanvas::package(),
                                 Rhi::TextureFormat::RGBA8_UNORM_SRGB,
                                 quality.m_skinTexels) &&
                             state->m_veins.create<VeinPaint>(
                                 renderer.device(),
                                 "veinCanvas",
                                 Junk::Shaders::VeinCanvas::package(),
                                 Rhi::TextureFormat::RGBA8_UNORM,
                                 VEIN_SIZE);
    state->m_clothBrush = CanvasBrush::create(
        renderer.device(), "clothCanvas", Junk::Shaders::ClothCanvas::package(), Rhi::TextureFormat::RGBA8_UNORM_SRGB);
    state->m_noWeave = GpuTexture::create(
        renderer.device(),
        "noWeave",
        {.m_width = 1, .m_height = 1, .m_texels = {128, 128, 255, 255}},
        GpuTexture::Kind::VALUES);
    state->m_noPicture = GpuTexture::create(
        renderer.device(),
        "noPicture",
        {.m_width = 1, .m_height = 1, .m_texels = {0, 0, 0, 0}},
        GpuTexture::Kind::COLOUR);
    state->m_shoulders = ShoulderMap::create(space);
    state->m_shoulderReaches =
        GpuTable::create(renderer.device(), "shoulders", ShoulderMap::AROUND + 1, ShoulderMap::RISES);
    state->m_shoulderTexels.resize((ShoulderMap::AROUND + 1) * ShoulderMap::RISES);
    if (!hasCanvases || state->m_clothBrush == nullptr || state->m_noWeave == nullptr ||
        state->m_noPicture == nullptr || state->m_shoulders == nullptr || state->m_shoulderReaches == nullptr ||
        !state->createSkeleton() || !state->createSamplers()) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<CharacterModel>(new CharacterModel(std::move(state)));
}

std::vector<std::string> CharacterModel::missingFiles(const CharacterRecipe& recipe) const {
    std::vector<std::string> wanted{
        std::string(SURFACE_FILE),
        std::string(PORE_FILE),
        std::string(MUSCLE_FILE),
        std::string(VEIN_FILE),
        std::string(HEAD_FILE),
        std::string(SKIN_FILE)};
    wanted.insert(wanted.end(), SKIN_IMAGES.begin(), SKIN_IMAGES.end());
    wanted.insert(wanted.end(), VEIN_IMAGES.begin(), VEIN_IMAGES.end());
    const std::string_view style = hairFile(recipe.m_hairStyle);
    if (!style.empty()) {
        wanted.push_back(std::string(HAIR_DIRECTORY) + std::string(style) + ".mdca");
    }
    for (std::size_t slot = 0; slot < SLOTS; ++slot) {
        const ClothStyle* style = m_state->clothOf(static_cast<Slot>(slot), recipe);
        if (style == nullptr) {
            continue;
        }
        const std::string stem = std::string(GARMENT_DIRECTORY) + std::string(style->m_name);
        for (const std::string_view ending : endingsOf(*style)) {
            wanted.push_back(stem + std::string(ending));
        }
    }
    const std::vector<std::string> pictures = State::picturesOf(recipe);
    wanted.insert(wanted.end(), pictures.begin(), pictures.end());
    std::erase_if(wanted, [&](const std::string& name) {
        return std::ranges::find(m_state->m_given, name) != m_state->m_given.end();
    });
    return wanted;
}

bool CharacterModel::addFile(std::string_view name, std::vector<std::byte> bytes) {
    bool read = false;
    if (std::unique_ptr<GpuTexture>* const map = m_state->skinMap(name); map != nullptr) {
        const std::optional<ColourImage> image = decodeImage(bytes);
        std::unique_ptr<GpuTexture> texture =
            image.has_value() ? GpuTexture::create(m_state->m_renderer.device(), name, *image, GpuTexture::Kind::VALUES)
                              : nullptr;
        read = texture != nullptr;
        *map = std::move(texture);
    } else if (std::unique_ptr<GpuTexture>* const source = m_state->paintSource(name); source != nullptr) {
        const std::optional<ColourImage> image =
            decodeImage(bytes, m_state->m_quality.m_skinTexels, name == SKIN_IMAGES.front());
        const auto kind = name == SKIN_IMAGES.front() ? GpuTexture::Kind::COLOUR : GpuTexture::Kind::VALUES;
        *source = image.has_value()
                      ? GpuTexture::create(m_state->m_renderer.device(), name, *image, kind, GpuTexture::Levels::FIRST)
                      : nullptr;
        read = *source != nullptr;
    } else if (name == VEIN_FILE) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        m_state->m_veinNetwork = arrays != nullptr ? VeinNetwork::create(*arrays) : nullptr;
        read = m_state->m_veinNetwork != nullptr;
    } else if (name == SKIN_FILE) {
        const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(std::move(bytes));
        m_state->m_skinDetails = arrays != nullptr ? SkinDetails::create(*arrays) : nullptr;
        read = m_state->m_skinDetails != nullptr;
    } else if (name.starts_with(HAIR_DIRECTORY)) {
        read = m_state->addHairFile(name, std::move(bytes));
    } else if (name.starts_with(GARMENT_DIRECTORY)) {
        read = m_state->addGarmentFile(name, bytes);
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
    const bool newBody = first || !sameBody(*before, recipe);
    const bool newClothes = first || !sameClothes(*before, recipe);
    if (first && (!state.paintSkin(recipe) || !state.paintVeins(recipe) || !state.createLooks())) {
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
    if (newBody || clothing(*before) != clothing(recipe)) {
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
    if (first || (!newBody && !sameScalp(*before, recipe))) {
        shown = state.wearHair(recipe, state.laidOut(recipe, state.combed(recipe))) && shown;
        state.m_combsLater = false;
        state.m_combed.reset();
        state.m_laid.reset();
    } else if (newBody || clothing(*before) != clothing(recipe)) {
        state.m_combsLater = true;
        state.m_combed.reset();
        state.m_laid.reset();
    }
    if (!first && !samePaint(*before, recipe)) {
        shown = state.paintSkin(recipe) && shown;
    }
    if (!first && !sameVeins(*before, recipe)) {
        shown = state.paintVeins(recipe) && shown;
    }
    state.applyDetail();
    return shown;
}

bool CharacterModel::refine() {
    State& state = *m_state;
    if (!state.m_recipe.has_value()) {
        return false;
    }
    if (std::exchange(state.m_beardLater, false)) {
        if (!state.growShort(State::BEARD, *state.m_recipe)) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=beard");
        }
        state.applyDetail();
    } else if (std::exchange(state.m_combsLater, false)) {
        state.m_combed = state.combed(*state.m_recipe);
    } else if (std::optional<WornHair> combed = std::exchange(state.m_combed, std::nullopt); combed.has_value()) {
        state.m_laid = state.laidOut(*state.m_recipe, *std::move(combed));
    } else if (std::optional<State::LaidHair> hair = std::exchange(state.m_laid, std::nullopt); hair.has_value()) {
        if (!state.wearHair(*state.m_recipe, *std::move(hair))) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=hair");
        }
        state.applyDetail();
    }
    return state.m_combsLater || state.m_combed.has_value() || state.m_laid.has_value();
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

void CharacterModel::pose(const Animator& animator, float seconds) {
    State& state = *m_state;
    state.m_scene.setLocalTransform(state.m_root, Transform{.translation = {0.0f, state.m_lift, 0.0f}});
    const std::span<const Transform> locals = animator.locals();
    for (std::size_t joint = 0; joint < locals.size(); ++joint) {
        state.m_scene.setLocalTransform(state.m_joints[joint], locals[joint]);
    }
    const auto movedBy = [&](std::size_t joint) {
        const Transform& posed = animator.globals()[joint];
        return Transform{
            .translation = posed.translation - rotate(posed.rotation, state.m_body.m_joints[joint]),
            .rotation = posed.rotation};
    };
    std::vector<Transform> moved(locals.size());
    for (std::size_t joint = 0; joint < moved.size(); ++joint) {
        moved[joint] = movedBy(joint);
    }
    state.flex(seconds, moved, animator.efforts());
    state.fillVeins(animator.globals()[state.m_chestJoint].translation.y + state.m_lift);
    const Vec3 headwind{0.0f, 0.0f, -animator.speed()};
    state.sway(seconds, moved, DRAUGHT + headwind);
    state.poseShoulders(moved);
    state.lightTeeth(animator.mouthOpen());
    if (!state.m_swingTexels.empty()) {
        const Transform head = movedBy(state.m_headJoint);
        const Vec3 chest = state.m_shoulders->centre();
        const Quat trunk = moved[state.m_chestJoint].rotation;
        if (std::exchange(state.m_settles, false)) {
            state.m_motion.settle(head, trunk);
            state.m_swungHead = head;
            state.m_swungChest = chest;
        }
        const std::array obstacles{
            HairObstacle{
                .m_skin = state.m_headSpace.get(),
                .m_moved = head,
                .m_movedBefore = state.m_swungHead,
                .m_widest = SKULL_HALF_WIDTH * state.m_scale},
            HairObstacle{
                .m_skin = state.m_shoulders.get(),
                .m_movedBefore = {.translation = state.m_swungChest - chest},
                .m_padding = OFF_THE_SHOULDERS}};
        if (state.m_motion.advance(seconds, head, headwind, obstacles, trunk)) {
            state.m_swungHead = head;
            state.m_swungChest = chest;
        }
        const std::vector<float> heights = state.m_motion.heightsOver(*state.m_shoulders, OFF_THE_SHOULDERS);
        for (std::size_t node = 0; node < state.m_swingTexels.size(); ++node) {
            const Vec3 swung = state.m_motion.swung(node);
            state.m_swingTexels[node] = {halfOf(swung.x), halfOf(swung.y), halfOf(swung.z), halfOf(heights[node])};
        }
        state.m_swing->write(state.m_swingTexels);
    }
    const Vec3 middle = transformPoint(movedBy(state.m_headJoint), state.headMiddle()) + Vec3{0.0f, state.m_lift, 0.0f};
    State::set(state.m_scalp.m_look, "head", Vec4::fromVec3(middle, 1.0f));
    State::upload(state.m_scalp.m_look);
    const float upper = state.m_body.m_eyes[0].m_blinkAngle;
    const float closed = animator.lidsClosed();
    State::set(
        state.m_eyeLook,
        "lids",
        Vec4{
            upper * (0.62f - closed) + animator.gazePitch() * 0.5f,
            -upper * 0.38f + animator.gazePitch() * 0.2f,
            state.m_eyeAge,
            3.7f});
    State::upload(state.m_eyeLook);
}

const BodyShape& CharacterModel::body() const noexcept {
    return m_state->m_body;
}

std::span<const WornCloth> CharacterModel::wornClothes() const noexcept {
    return m_state->m_worn;
}

const Soles& CharacterModel::soles() const noexcept {
    return m_state->m_soles;
}

const ModelTimings& CharacterModel::timings() const noexcept {
    return m_state->m_timings;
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
    std::ranges::for_each(state.m_short, [&](const State::Growth& growth) { count(growth.m_piece); });
    count(state.m_fringe.m_piece);
    count(state.m_scalp.m_piece);
    return triangles;
}

}  // namespace MakersDozen::Creator
