#include "MakersDozen/Creator/CharacterModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <utility>

#include "Easing.h"
#include "EyeMesh.h"
#include "GpuResources.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Mat4.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/StandardMaterial.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Sampler.h"
#include "Junk/Shaders/CreatorStudioVariants.h"
#include "Junk/Shaders/HumanClothVariants.h"
#include "Junk/Shaders/HumanEyeVariants.h"
#include "Junk/Shaders/HumanHairCasterVariants.h"
#include "Junk/Shaders/HumanHairVariants.h"
#include "Junk/Shaders/HumanSkinVariants.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/HairMotion.h"
#include "MakersDozen/Creator/HairShade.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/ShortHair.h"
#include "MakersDozen/Creator/SkinPainter.h"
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
constexpr std::string_view SKIN_DIRECTORY = "skins/";
constexpr std::string_view GARMENT_DIRECTORY = "garments/";
constexpr std::string_view HAIR_DIRECTORY = "hair/";
constexpr std::string_view HEAD_FILE = "hair/head.mdca";
constexpr std::string_view SURFACE_FILE = "skin_surface.png";
constexpr std::string_view PORE_FILE = "skin_pores.png";
constexpr float TEMPLATE_HEIGHT = 1.62f;
constexpr float TEMPLATE_EYE_RADIUS = 0.0128f;
constexpr float JOINT_REACH = 0.6f;
constexpr float CASTER_SHARE = 0.45f;
constexpr float CASTER_WIDTH = 0.0024f;
constexpr float SKULL_HALF_WIDTH = 0.0735f;
constexpr float SKULL_HOLD = 0.45f;
constexpr float HAIR_GAP = 0.004f;
/// The hairs a strand of the head's hair stands for from afar.
constexpr float HAIR_BUNDLE = 3.4f;
/// Fewest strands drawn from afar, as a share, and how many more are drawn than would just cover the hair.
constexpr float FEWEST_STRANDS = 0.25f;
constexpr float SPARE_STRANDS = 1.3f;
/// How many pixels a metre covers in the picture where a character is close enough for its finest meshes, and for hair
/// drawn as smooth curves and with all points of its strands.
constexpr float FINE_FROM = 800.0f;
constexpr float SMOOTH_HAIR_FROM = 1500.0f;
constexpr float FULL_HAIR_FROM = 480.0f;
/// By how much the size in the picture changes before the levels of detail are chosen again.
constexpr float DETAIL_STEP = 1.05f;
/// The share of its points hair keeps on a device that draws fewer strands, and the share of strands from which on it
/// keeps all.
constexpr float FEWER_POINTS = 0.65f;
constexpr float ALL_POINTS_FROM = 0.75f;
constexpr float TUCK = 0.0035f;
constexpr int BARE_RINGS = 3;
/// The share of its thickness clothing keeps when an arm lies on it.
constexpr float ARMS_PRESS_CLOTH = 0.5f;
constexpr std::uint16_t ANISOTROPY = 8;
/// How many marks there are on a square metre of skin at the most.
constexpr float FRECKLES_ANYWHERE = 1500.0f;
constexpr float FRECKLES_ON_CHEEKS = 26000.0f;
constexpr float AGE_SPOTS = 500.0f;

/// A garment's files and cloth.
struct ClothStyle {
    std::string_view m_name{};
    float m_roughness = 0.85f;
    float m_fibres = 0.25f;
    float m_threads = 520.0f;
    float m_weave = 0.6f;
    float m_reflectance = 0.035f;
    bool m_hasNormals = true;
    bool m_tinted = false;
};

constexpr std::array<ClothStyle, static_cast<std::size_t>(TopGarment::COUNT)> TOPS{{
    {},
    {.m_name = "tee", .m_fibres = 0.32f, .m_tinted = true},
    {.m_name = "fitted_tee", .m_fibres = 0.30f, .m_tinted = true},
    {.m_name = "crop_top", .m_roughness = 0.75f, .m_fibres = 0.22f, .m_tinted = true},
    {.m_name = "striped_shirt", .m_fibres = 0.26f},
    {.m_name = "blouse", .m_roughness = 0.62f, .m_fibres = 0.20f, .m_threads = 800.0f, .m_weave = 0.4f},
    {.m_name = "field_jacket", .m_roughness = 0.78f, .m_fibres = 0.16f, .m_threads = 420.0f},
    {.m_name = "suit_jacket", .m_roughness = 0.70f, .m_fibres = 0.30f, .m_threads = 700.0f, .m_hasNormals = false},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(BottomGarment::COUNT)> BOTTOMS{{
    {.m_name = "jeans", .m_roughness = 0.88f, .m_fibres = 0.14f, .m_threads = 460.0f, .m_weave = 0.9f},
    {.m_name = "slim_jeans", .m_roughness = 0.88f, .m_fibres = 0.14f, .m_threads = 460.0f, .m_weave = 0.9f},
    {.m_name = "leggings", .m_roughness = 0.62f, .m_fibres = 0.18f, .m_weave = 0.35f, .m_tinted = true},
    {.m_name = "skirt", .m_roughness = 0.80f, .m_fibres = 0.28f, .m_tinted = true},
    {.m_name = "denim_shorts", .m_roughness = 0.88f, .m_fibres = 0.14f, .m_threads = 460.0f, .m_weave = 0.9f},
    {.m_name = "sport_shorts", .m_roughness = 0.60f, .m_fibres = 0.16f, .m_weave = 0.4f, .m_tinted = true},
    {.m_name = "suit_trousers", .m_roughness = 0.70f, .m_fibres = 0.30f, .m_threads = 700.0f, .m_hasNormals = false},
}};

constexpr std::array<ClothStyle, static_cast<std::size_t>(Footwear::COUNT)> SHOES{{
    {},
    {.m_name = "leather_shoes", .m_roughness = 0.46f, .m_fibres = 0.0f, .m_weave = 0.0f, .m_reflectance = 0.045f},
    {.m_name = "trainers", .m_roughness = 0.60f, .m_fibres = 0.05f, .m_weave = 0.2f, .m_hasNormals = false},
}};

enum class Slot : std::size_t {
    TOP,
    BOTTOM,
    SHOES,
    COUNT,
};
constexpr std::size_t SLOTS = static_cast<std::size_t>(Slot::COUNT);
constexpr std::array<std::size_t, SLOTS> DRESSING_ORDER{2, 1, 0};
constexpr std::array<float, SLOTS> CLOTH_CLEARANCE{0.0042f, 0.0030f, 0.0015f};

struct SkinVertex {
    Vec3 m_position{};
    std::array<std::int16_t, 4> m_normal{};
    std::array<std::int16_t, 4> m_tangent{};
    std::array<std::uint16_t, 2> m_uv{};
    std::array<std::uint8_t, 4> m_colour{};
    JointInfluences m_influences{};
};
static_assert(sizeof(SkinVertex) == 44);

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
            {Input::COLOR0, Format::UNORM8X4, 32},
            {Input::JOINTS0, Format::UINT8X4, 36},
            {Input::WEIGHTS0, Format::UNORM8X4, 40}}};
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
            {Input::TANGENT, Format::FLOAT32X4, 24},
            {Input::JOINTS0, Format::UINT8X4, 40},
            {Input::WEIGHTS0, Format::UNORM8X4, 44}}};
}

std::int16_t signedShare(float value) {
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
}

std::array<std::int16_t, 4> packed(const Vec3& direction, float w) {
    return {signedShare(direction.x), signedShare(direction.y), signedShare(direction.z), signedShare(w)};
}

float linearLevel(std::uint32_t level) {
    const float value = static_cast<float>(level & 0xFFu) / 255.0f;
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

Vec3 linearColour(std::uint32_t colour) {
    return {linearLevel(colour >> 16u), linearLevel(colour >> 8u), linearLevel(colour)};
}

std::uint8_t encodedLevel(float light) {
    const float value = light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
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
    constexpr std::array<float R::*, 20> SHAPES{
        &R::m_gender,    &R::m_ageYears,    &R::m_heightCentimetres, &R::m_muscle,
        &R::m_weight,    &R::m_proportions, &R::m_african,           &R::m_asian,
        &R::m_caucasian, &R::m_noseWidth,   &R::m_noseLength,        &R::m_noseBridge,
        &R::m_jawWidth,  &R::m_chinLength,  &R::m_cheekbones,        &R::m_lipFullness,
        &R::m_eyeSize,   &R::m_eyeTilt,     &R::m_browHeight,        &R::m_earSize};
    return std::ranges::all_of(SHAPES, [&](float R::*shape) { return a.*shape == b.*shape; });
}

/// How far the clothes on the shoulders stand off the skin.
float clothing(const CharacterRecipe& recipe) {
    switch (wornTop(recipe)) {
        case TopGarment::NONE:
        case TopGarment::COUNT:
            return 0.0f;
        case TopGarment::FITTED_TEE:
        case TopGarment::CROP_TOP:
            return 0.010f;
        case TopGarment::TEE:
        case TopGarment::STRIPED_SHIRT:
        case TopGarment::BLOUSE:
            return 0.018f;
        case TopGarment::FIELD_JACKET:
        case TopGarment::SUIT_JACKET:
            return 0.030f;
    }
    return 0.0f;
}

bool sameClothes(const CharacterRecipe& a, const CharacterRecipe& b) {
    return wornTop(a) == wornTop(b) && a.m_bottom == b.m_bottom && a.m_footwear == b.m_footwear;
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
          Junk::Shaders::HumanClothVariants::sources(),
          Junk::Shaders::HumanHairVariants::sources(),
          Junk::Shaders::HumanHairCasterVariants::sources(),
          Junk::Shaders::CreatorStudioVariants::sources()}) {
        sources.insert(sources.end(), family.begin(), family.end());
    }
    return sources;
}

struct CharacterModel::State {
    /// A material registered with the renderer.
    struct Look {
        std::shared_ptr<Render::Material> m_material{};
        Render::MaterialHandle m_handle{};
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
        /// The greatest width of a strand, in metres.
        float m_width = 0.0002f;
    };

    struct Wardrobe {
        std::unique_ptr<Garment> m_garment{};
        std::unique_ptr<GpuTexture> m_albedo{};
        std::unique_ptr<GpuTexture> m_normals{};
        Look m_look{};
    };

    State(
        Render::ForwardRenderer& renderer,
        const Render::MaterialShaderLibrary& library,
        Render::SceneGraph& scene,
        const BodySpace& space) :
            m_renderer(renderer), m_library(library), m_scene(scene), m_space(space) {
    }

    ~State() {
        clearPiece(m_bodyPiece);
        clearPiece(m_eyePiece);
        for (Piece& piece : m_clothes) {
            clearPiece(piece);
        }
        clearGrowth(m_scalp);
        std::ranges::for_each(m_short, [this](Growth& growth) { clearGrowth(growth); });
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
        if (!look.m_handle.isNull()) {
            m_renderer.removeMaterial(look.m_handle);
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
                 .m_maxAnisotropy = ANISOTROPY});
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

    /// How many pixels a metre of the character covers in the picture.
    [[nodiscard]] float pixels() const {
        return m_detail.m_pixelsPerMetre / std::max(m_detail.m_distance, 0.05f);
    }

    /// The share of the head's strands that is drawn. From afar, where a strand is thinner than a pixel and only some
    /// would be drawn, only those are.
    [[nodiscard]] float strandShare() const {
        const float covered = m_scalp.m_width * HAIR_BUNDLE * pixels() / std::sqrt(m_detail.m_hair);
        return m_detail.m_hair * std::clamp(covered * SPARE_STRANDS, FEWEST_STRANDS, 1.0f);
    }

    /// Chooses the levels of detail for the character's size in the picture.
    void applyDetail() {
        const float size = pixels();
        const std::size_t level = size < FINE_FROM ? 1 : 0;
        showLevel(m_bodyPiece, level);
        std::ranges::for_each(m_clothes, [&](Piece& piece) { showLevel(piece, level); });
        const std::size_t curves = size > SMOOTH_HAIR_FROM ? 0 : size > FULL_HAIR_FROM ? 1 : 2;
        showLevel(m_scalp.m_piece, curves);
        std::ranges::for_each(m_short, [&](Growth& growth) { showLevel(growth.m_piece, curves); });
        if (m_scalp.m_piece.m_mesh != nullptr) {
            m_scalp.m_piece.m_mesh->setShare(strandShare());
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
                style = &BOTTOMS[static_cast<std::size_t>(recipe.m_bottom)];
                break;
            case Slot::SHOES:
                style = &SHOES[static_cast<std::size_t>(recipe.m_footwear)];
                break;
            case Slot::COUNT:
                break;
        }
        return style == nullptr || style->m_name.empty() ? nullptr : style;
    }

    bool addGarmentFile(std::string_view name, const std::vector<std::byte>& bytes) {
        const std::string_view file = name.substr(GARMENT_DIRECTORY.size());
        const auto stem = [&](std::string_view suffix) {
            return std::string(file.substr(0, file.size() - suffix.size()));
        };
        if (file.ends_with(".mdca")) {
            const std::unique_ptr<ArrayFile> arrays = ArrayFile::create(bytes);
            Wardrobe& worn = m_wardrobe[stem(".mdca")];
            worn.m_garment = arrays == nullptr
                                 ? nullptr
                                 : Garment::create(*arrays, m_body.m_cage.size(), m_space.surface().surfaceSize());
            return worn.m_garment != nullptr;
        }
        const bool normals = file.ends_with("_normal.jpg");
        const std::optional<ColourImage> image = decodeImage(bytes);
        if (!image.has_value()) {
            return false;
        }
        std::unique_ptr<GpuTexture> texture = GpuTexture::create(m_renderer.device(), file, *image, !normals);
        const bool created = texture != nullptr;
        if (normals) {
            m_wardrobe[stem("_normal.jpg")].m_normals = std::move(texture);
        } else {
            m_wardrobe[stem("_diffuse.jpg")].m_albedo = std::move(texture);
        }
        return created;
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
                std::unique_ptr<Hairdo> hairdo = Hairdo::create(*arrays, style, m_scalpThresholds.size());
                const bool read = hairdo != nullptr;
                m_hairdos[style] = std::move(hairdo);
                return read;
            }
        }
        return false;
    }

    bool prepareCloth(const ClothStyle& style, Wardrobe& worn) {
        if (worn.m_look.m_material != nullptr) {
            return true;
        }
        const std::array textures{
            Render::MaterialTexture{"albedoTexture", worn.m_albedo->view()},
            Render::MaterialTexture{
                "normalTexture",
                worn.m_normals == nullptr ? m_renderer.materialDefaults().flatNormal() : worn.m_normals->view()}};
        const std::array samplers{Render::MaterialSampler{"clothSampler", m_wrapping}};
        if (!createLook(worn.m_look, "HumanCloth", textures, samplers, {.m_doubleSided = true})) {
            return false;
        }
        set(worn.m_look, "weave", Vec4{style.m_roughness, style.m_fibres, style.m_threads, style.m_weave});
        set(worn.m_look, "finish", Vec4{style.m_reflectance, 0.0f, 0.0f, 0.0f});
        return true;
    }

    void dye(const CharacterRecipe& recipe) {
        for (std::size_t slot = 0; slot < SLOTS; ++slot) {
            const ClothStyle* style = clothOf(static_cast<Slot>(slot), recipe);
            if (style == nullptr) {
                continue;
            }
            const Vec3 dyed =
                linearColour(static_cast<Slot>(slot) == Slot::TOP ? recipe.m_topColour : recipe.m_bottomColour);
            const Vec3 colour = style->m_tinted ? dyed * 1.12f : Vec3{1.0f, 1.0f, 1.0f};
            Look& look = m_wardrobe[std::string(style->m_name)].m_look;
            set(look, "tint", Vec4::fromVec3(colour, style->m_hasNormals ? 0.9f : 0.0f));
            upload(look);
        }
    }

    [[nodiscard]] std::vector<std::byte> clothVertices(const Garment& garment, const SurfaceShape& shape) const {
        const RefinedSurface& surface = garment.surface();
        const std::vector<Vec4> tangents = surface.tangents(shape);
        std::vector<SkinVertex> vertices(surface.sources().size());
        for (std::size_t at = 0; at < vertices.size(); ++at) {
            const std::uint32_t source = surface.sources()[at];
            vertices[at] = vertexOf(surface, shape, tangents[at], at, source);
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
        const Vec2 uv = surface.uvs()[at];
        return {
            .m_position = shape.m_positions[source],
            .m_normal = packed(shape.m_normals[source], 0.0f),
            .m_tangent = packed(tangent.xyz(), tangent.w),
            .m_uv =
                {static_cast<std::uint16_t>(std::lround(uv.x * 65535.0f)),
                 static_cast<std::uint16_t>(std::lround(uv.y * 65535.0f))},
            .m_influences = surface.influences()[source]};
    }

    bool dress(const CharacterRecipe& recipe) {
        const bool overTrousers = clothOf(Slot::TOP, recipe) != nullptr;
        m_covered.assign(m_space.surface().surfaceSize(), false);
        m_lift = 0.0f;
        ClothLayers layers;
        layers.add(m_body.m_surface);
        for (const std::size_t slot : DRESSING_ORDER) {
            const ClothStyle* style = clothOf(static_cast<Slot>(slot), recipe);
            if (style == nullptr) {
                clearPiece(m_clothes[slot]);
                m_shownCloth[slot] = nullptr;
                continue;
            }
            Wardrobe& worn = m_wardrobe[std::string(style->m_name)];
            if (!prepareCloth(*style, worn)) {
                return false;
            }
            GarmentFit fit{.m_least = 0.0022f};
            if (static_cast<Slot>(slot) == Slot::TOP) {
                fit = {.m_least = 0.0035f, .m_leastAtWaist = 0.0125f};
            } else if (static_cast<Slot>(slot) == Slot::BOTTOM && overTrousers) {
                fit.m_mostAtWaist = 0.0065f;
            }
            SurfaceShape shape = worn.m_garment->shape(m_body, fit);
            layers.clear(shape, worn.m_garment->surface().corners(), CLOTH_CLEARANCE[slot]);
            worn.m_garment->surface().shade(shape);
            if (static_cast<Slot>(slot) != Slot::TOP) {
                layers.add(shape);
            }
            for (std::size_t vertex = 0; vertex < m_covered.size(); ++vertex) {
                m_covered[vertex] = m_covered[vertex] || worn.m_garment->covers(vertex);
            }
            if (static_cast<Slot>(slot) == Slot::SHOES) {
                const auto sole = std::ranges::min_element(shape.m_positions, {}, &Vec3::y);
                m_lift = std::max(-sole->y, 0.0f);
            }
            const std::vector<std::byte> vertices = clothVertices(*worn.m_garment, shape);
            if (m_shownCloth[slot] == style && m_clothes[slot].m_mesh != nullptr) {
                if (!m_clothes[slot].m_mesh->writeVertices(vertices) || !wearSkin(m_clothes[slot])) {
                    return false;
                }
                continue;
            }
            const std::array parts{GpuMesh::Part{.m_material = worn.m_look.m_handle}};
            if (!placePiece(
                    m_clothes[slot],
                    GpuMesh::create(
                        m_renderer, style->m_name, skinLayout(), vertices, worn.m_garment->surface().levels(), parts),
                    Render::Skin{m_bodySkin, m_joints},
                    {})) {
                return false;
            }
            m_shownCloth[slot] = style;
        }
        return hideCoveredSkin();
    }

    /// Uncovers the skin close to the edges of the clothes, where it can be seen under them.
    void bareEdges() {
        const RefinedSurface& surface = m_space.surface();
        for (int ring = 0; ring < BARE_RINGS; ++ring) {
            const std::vector<bool> before = m_covered;
            for (std::size_t corner = 0; corner < surface.triangles().size(); corner += 3) {
                const std::span<const std::uint32_t> triangle = surface.triangles().subspan(corner, 3);
                if (!std::ranges::all_of(triangle, [&](std::uint32_t at) { return before[surface.sources()[at]]; })) {
                    for (const std::uint32_t at : triangle) {
                        m_covered[surface.sources()[at]] = false;
                    }
                }
            }
        }
    }

    /// Draws the skin under the clothes in, so it does not show through them where they lie close.
    bool tuckSkin() {
        const std::span<const std::uint32_t> sources = m_space.surface().sources();
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const Vec3 skin = m_body.m_surface.m_positions[sources[at]];
            const Vec3 normal = m_body.m_surface.m_normals[sources[at]];
            m_bodyVertices[at].m_position = m_covered[sources[at]] ? skin - normal * TUCK : skin;
        }
        return m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices)));
    }

    bool hideCoveredSkin() {
        if (!tuckSkin()) {
            return false;
        }
        bareEdges();
        const RefinedSurface& surface = m_space.surface();
        const std::vector<std::vector<std::uint32_t>> levels = surface.levels();
        bool written = true;
        for (std::size_t level = 0; level < levels.size(); ++level) {
            std::vector<std::uint32_t> shown;
            shown.reserve(levels[level].size());
            for (std::size_t corner = 0; corner < levels[level].size(); corner += 3) {
                const std::span<const std::uint32_t> triangle = std::span(levels[level]).subspan(corner, 3);
                if (!std::ranges::all_of(
                        triangle, [&](std::uint32_t at) { return m_covered[surface.sources()[at]]; })) {
                    shown.insert(shown.end(), triangle.begin(), triangle.end());
                }
            }
            written = m_bodyPiece.m_mesh->writeIndices(level, shown) && written;
        }
        return written;
    }

    /// Moves `piece` with the body's current skin.
    bool wearSkin(Piece& piece) {
        return piece.m_entity.isNull() || m_scene.setComponent(piece.m_entity, Render::Skin{m_bodySkin, m_joints});
    }

    bool shapeBody(const CharacterRecipe& recipe) {
        m_body = m_space.shape(recipe);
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
        }
        shadeBody();
        if (m_bodyPiece.m_mesh == nullptr) {
            const std::array parts{GpuMesh::Part{.m_material = m_skinLook.m_handle}};
            if (!placePiece(
                    m_bodyPiece,
                    GpuMesh::create(
                        m_renderer,
                        "body",
                        skinLayout(),
                        std::as_bytes(std::span(m_bodyVertices)),
                        surface.levels(),
                        parts),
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
        if (!wearSkin(m_scalp.m_piece)) {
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

    /// Fills in what the skin's vertices carry besides their shape, with the shade of the hair over them.
    void shadeBody() {
        const RefinedSurface& surface = m_space.surface();
        std::vector<std::uint8_t> occlusion(m_space.occlusion().begin(), m_space.occlusion().end());
        const float around = m_body.m_eyes[0].m_centre.y - 0.25f * m_scale;
        for (std::size_t vertex = 0; vertex < occlusion.size(); ++vertex) {
            const Vec3 point = m_body.m_surface.m_positions[vertex];
            if (point.y > around) {
                const float seen = m_shade.seen(point, m_body.m_surface.m_normals[vertex]);
                occlusion[vertex] =
                    static_cast<std::uint8_t>(static_cast<float>(occlusion[vertex]) * (0.25f + 0.75f * seen));
            }
        }
        for (std::size_t at = 0; at < m_bodyVertices.size(); ++at) {
            const std::uint32_t source = surface.sources()[at];
            m_bodyVertices[at].m_colour = {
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

    bool combHair(const CharacterRecipe& recipe) {
        const Stopwatch watch;
        const auto style = m_hairdos.find(recipe.m_hairStyle);
        WornHair hair;
        if (style != m_hairdos.end()) {
            const std::vector<HairRoot> roots = m_follicles->roots(HairGroup::SCALP, m_body);
            hair = style->second->wear(
                *m_headSpace, roots, recipe, m_detail.m_hair < ALL_POINTS_FROM ? FEWER_POINTS : 1.0f);
            m_scalp.m_width = style->second->styling().m_width * std::sqrt(m_scale);
            hair.m_strands.m_width = m_scalp.m_width;
            m_scalpRoughness = style->second->styling().m_roughness;
        }
        m_shade = HairShade(hair.m_strands);
        const Vec3 centre = headMiddle();
        const bool placed =
            hang(hair.m_guides, style == m_hairdos.end() ? 0.5f : style->second->styling().m_stiffness) &&
            placeGrowth(
                m_scalp,
                layOutScalp(hair, m_shade, centre),
                {.m_root = 0.75f, .m_tip = recipe.m_hairStyle == HairStyle::BUZZ ? 0.8f : 0.30f},
                static_cast<float>(m_headJoint),
                centre,
                true);
        colourHair(recipe);
        shadeBody();
        const bool shaded = m_bodyPiece.m_mesh->writeVertices(std::as_bytes(std::span(m_bodyVertices)));
        m_timings.m_hair = watch.milliseconds();
        return placed && shaded;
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
        if (sheet.m_count == 0) {
            clearGrowth(growth);
            return true;
        }
        const bool fits = growth.m_table != nullptr && growth.m_table->width() == sheet.m_width &&
                          growth.m_table->height() >= sheet.m_height && growth.m_points == sheet.m_points;
        if (!fits && !createGrowth(growth, sheet, casts)) {
            clearGrowth(growth);
            return false;
        }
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
            set(*look,
                "swing",
                Vec4{
                    swings ? static_cast<float>(m_swing->height()) : 0.0f,
                    swings ? static_cast<float>(m_swing->width()) : 1.0f,
                    taper.m_tip,
                    0.0f});
        }
        growth.m_piece.m_mesh->setRepeats(sheet.m_count / STRANDS_PER_REPEAT);
        return growth.m_table->write(sheet.m_texels);
    }

    bool createGrowth(Growth& growth, const StrandSheet& sheet, bool casts) {
        clearGrowth(growth);
        growth.m_points = sheet.m_points;
        growth.m_table = GpuTable::create(m_renderer.device(), "strands", sheet.m_width, sheet.m_height);
        if (growth.m_table == nullptr) {
            return false;
        }
        const std::array textures{
            Render::MaterialTexture{"strandTexture", growth.m_table->view()},
            Render::MaterialTexture{"swingTexture", (m_swing == nullptr ? growth.m_table : m_swing)->view()}};
        const std::array samplers{Render::MaterialSampler{"swingSampler", m_clamping}};
        constexpr Render::MaterialOptions HAIR{.m_alphaMode = Junk::Assets::AlphaMode::MASK, .m_doubleSided = true};
        if (!createLook(growth.m_look, "HumanHair", textures, samplers, HAIR) ||
            (casts && !createLook(growth.m_caster, "HumanHairCaster", textures, samplers, {.m_doubleSided = true}))) {
            return false;
        }
        const std::uint32_t halves = (sheet.m_points - 1) * 2;
        std::vector<RibbonCorner> corners;
        std::array<std::vector<std::uint32_t>, 3> levels;
        for (std::uint32_t strand = 0; strand < STRANDS_PER_REPEAT; ++strand) {
            const auto first = static_cast<std::uint32_t>(corners.size());
            for (std::uint32_t half = 0; half <= halves; ++half) {
                const float place = static_cast<float>(half) * 0.5f;
                corners.push_back({place, -1.0f, static_cast<float>(strand)});
                corners.push_back({place, 1.0f, static_cast<float>(strand)});
            }
            for (std::uint32_t level = 0; level < levels.size(); ++level) {
                const std::uint32_t stride = 1u << level;
                for (std::uint32_t half = 0; half < halves; half += stride) {
                    const std::uint32_t from = first + half * 2;
                    const std::uint32_t to = first + std::min(half + stride, halves) * 2;
                    levels[level].insert(levels[level].end(), {from, from + 1, to, to, from + 1, to + 1});
                }
            }
        }
        std::vector<GpuMesh::Part> parts{{.m_material = growth.m_look.m_handle}};
        if (casts) {
            parts.push_back({.m_material = growth.m_caster.m_handle, .m_share = CASTER_SHARE});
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

    bool growShort(const CharacterRecipe& recipe) {
        const HairShade open;
        bool placed = true;
        for (std::size_t index = 0; index < SHORT_GROUPS.size(); ++index) {
            const HairGroup group = SHORT_GROUPS[index];
            const std::vector<HairRoot> roots = m_follicles->roots(group, m_body);
            const float size = group == HairGroup::BODY ? tall() : m_scale;
            const HeadSpace* skin = group == HairGroup::BODY ? nullptr : m_headSpace.get();
            const Strands strands = growShortHair(group, roots, skin, recipe, size, m_covered);
            m_short[index].m_width = strands.m_width;
            const StrandTaper taper = group == HairGroup::BEARD && recipe.m_beardStyle == BeardStyle::STUBBLE
                                          ? StrandTaper{.m_root = 1.0f, .m_tip = 0.8f}
                                          : StrandTaper{.m_root = 0.9f, .m_tip = 0.12f};
            const StrandSheet sheet = layOutShort(
                strands, roots, m_space.surface().influences(), group == HairGroup::BEARD ? HairShade(strands) : open);
            placed = placeGrowth(m_short[index], sheet, taper, -1.0f, {}, group == HairGroup::BEARD) && placed;
        }
        colourHair(recipe);
        return placed;
    }

    void colourHair(const CharacterRecipe& recipe) {
        const Vec3 colour = hairColour(recipe.m_hairDarkness, recipe.m_hairRedness);
        const Vec3 tip = hairColour(recipe.m_hairDarkness * 0.90f, recipe.m_hairRedness);
        const Vec4 grey{0.50f, 0.49f, 0.475f, recipe.m_greying};
        const float thicker = 1.0f / std::sqrt(m_detail.m_hair);
        const float bundled = HAIR_BUNDLE * m_detail.m_hair / strandShare();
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
        const Vec3 brow =
            hairColour(std::clamp(recipe.m_hairDarkness * 0.85f + 0.09f, 0.0f, 0.93f), recipe.m_hairRedness * 0.7f);
        const Vec3 lash = hairColour(std::clamp(recipe.m_hairDarkness * 0.5f + 0.49f, 0.0f, 0.985f), 0.2f);
        const Vec3 beard =
            hairColour(recipe.m_hairDarkness * 0.96f, std::min(recipe.m_hairRedness * 1.25f + 0.05f, 1.0f));
        paint(m_short[0].m_look, brow, brow, m_short[0].m_width, 0.45f, 0.35f);
        paint(m_short[1].m_look, lash, lash, m_short[1].m_width, 0.45f, 0.4f, 1.5f);
        paint(m_short[2].m_look, beard, beard, m_short[2].m_width, 0.42f, 0.22f);
        paint(m_short[3].m_look, colour, colour, m_short[3].m_width, 0.45f, 0.5f);
        paint(m_short[2].m_caster, beard, beard, m_short[2].m_width, 0.4f, 0.7f, 6.0f);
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
        set(m_skinLook, "scale", Vec4{1.0f / 2048.0f, 1.0f / 2048.0f, 26.0f, 0.0f});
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
        std::optional<ColourImage> image = m_painter.mix(skinShares(recipe));
        if (!image.has_value()) {
            return false;
        }
        paintMarks(*image, recipe);
        bool written = false;
        if (m_albedo == nullptr) {
            m_albedo = GpuTexture::create(m_renderer.device(), "skin", *image, true);
            written = m_albedo != nullptr;
        } else {
            written = m_albedo->write(*image);
        }
        m_timings.m_skin = watch.milliseconds();
        return written;
    }

    void paintMarks(ColourImage& image, const CharacterRecipe& recipe) {
        const auto texels = [&](float width) { return width / static_cast<float>(image.m_width); };
        const Vec3 hair = hairColour(recipe.m_hairDarkness, recipe.m_hairRedness) * 0.7f;
        const std::array<std::uint8_t, 3> dark{encodedLevel(hair.x), encodedLevel(hair.y), encodedLevel(hair.z)};
        std::vector<HairMark> marks;
        const auto mark = [&](const HairPlace& place, float metres, float strength) {
            marks.push_back(
                {.m_root = place.m_uv,
                 .m_along = {place.m_perMetre.x * metres, place.m_perMetre.y * metres},
                 .m_strength = strength});
        };
        const auto shade = [&](const HairPlace& place, float reach, float strength) {
            const float length = std::hypot(place.m_perMetre.x, place.m_perMetre.y) * reach;
            for (int line = -2; line <= 2; ++line) {
                const float across = static_cast<float>(line) * 0.5f * length;
                const float along = std::sqrt(std::max(length * length - across * across, 0.0f));
                marks.push_back(
                    {.m_root = {place.m_uv.x - along, place.m_uv.y + across},
                     .m_along = {along * 2.0f, 0.0f},
                     .m_strength = strength});
            }
        };
        const float scalp = recipe.m_hairStyle == HairStyle::BALD   ? 0.02f
                            : recipe.m_hairStyle == HairStyle::BUZZ ? 0.80f
                                                                    : 0.55f;
        const std::vector<HairPlace> scalpPlaces = m_follicles->places(HairGroup::SCALP, m_space.surface(), m_body);
        for (std::size_t index = 0; index < scalpPlaces.size(); ++index) {
            const bool lost = m_scalpThresholds[index] < recipe.m_recession;
            const float strength = (lost ? 0.05f : scalp) * (0.4f + 0.6f * recipe.m_hairDensity);
            mark(scalpPlaces[index], 0.0026f, strength);
            shade(scalpPlaces[index], 0.0030f, strength * 0.22f);
        }
        const float beard = (1.0f - recipe.m_gender) * (recipe.m_beardStyle == BeardStyle::SHAVEN ? 0.16f : 0.34f);
        const std::vector<HairPlace> beardPlaces = m_follicles->places(HairGroup::BEARD, m_space.surface(), m_body);
        for (std::size_t index = 0; index < beardPlaces.size() && beard > 0.01f; ++index) {
            const bool grown = beardGrows(recipe.m_beardStyle, m_beardThresholds[index]);
            mark(beardPlaces[index], 0.0008f, grown ? 0.26f : beard * 0.5f);
            shade(beardPlaces[index], 0.0016f, (grown ? 0.050f : 0.022f) * (1.0f - recipe.m_gender));
        }
        for (const HairPlace& place : m_follicles->places(HairGroup::BROW, m_space.surface(), m_body)) {
            shade(place, 0.0012f, 0.02f + 0.05f * recipe.m_browThickness);
        }
        drawHairMarks(image, marks, dark);
        paintFreckles(image, recipe, texels(1.0f));
    }

    /// The area of skin around every vertex, in square metres.
    [[nodiscard]] std::vector<float> skinAreas() const {
        const std::span<const std::uint32_t> corners = m_space.surface().corners();
        std::vector<float> areas(m_body.m_surface.m_positions.size(), 0.0f);
        for (std::size_t corner = 0; corner < corners.size(); corner += 3) {
            const Vec3 a = m_body.m_surface.m_positions[corners[corner]];
            const Vec3 b = m_body.m_surface.m_positions[corners[corner + 1]];
            const Vec3 c = m_body.m_surface.m_positions[corners[corner + 2]];
            const float third = length(cross(b - a, c - a)) / 6.0f;
            for (const std::uint32_t at : corners.subspan(corner, 3)) {
                areas[at] += third;
            }
        }
        return areas;
    }

    void paintFreckles(ColourImage& image, const CharacterRecipe& recipe, float texel) const {
        const float old = std::clamp((recipe.m_ageYears - 45.0f) / 40.0f, 0.0f, 1.0f);
        const RefinedSurface& surface = m_space.surface();
        const std::vector<float> areas = skinAreas();
        std::vector<HairMark> spots;
        for (std::uint32_t vertex = 0; vertex < surface.sources().size(); ++vertex) {
            const std::uint32_t source = surface.sources()[vertex];
            const float reddens = static_cast<float>(m_blush[source]) / 255.0f;
            const float dense =
                recipe.m_freckles * (FRECKLES_ANYWHERE + FRECKLES_ON_CHEEKS * reddens) + old * AGE_SPOTS;
            if (scatter(vertex, 41) >= dense * areas[source]) {
                continue;
            }
            const float radius = (0.7f + 1.3f * scatter(vertex, 42)) * texel;
            const float strength = 0.10f + 0.24f * scatter(vertex, 43);
            const Vec2 uv = surface.uvs()[vertex];
            const Vec2 centre{
                uv.x + scatterAround(vertex, 44) * texel * 6.0f, uv.y + scatterAround(vertex, 45) * texel * 6.0f};
            for (int line = -1; line <= 1; ++line) {
                const float reach = line == 0 ? radius : radius * 0.6f;
                spots.push_back(
                    {.m_root = {centre.x - reach, centre.y + static_cast<float>(line) * radius * 0.7f},
                     .m_along = {reach * 2.0f, 0.0f},
                     .m_strength = strength});
            }
        }
        drawHairMarks(image, spots, {104, 58, 36});
    }

    bool createLooks() {
        const Rhi::TextureViewHandle scattering = m_renderer.materialDefaults().skinScatteringLookup();
        const std::array textures{
            Render::MaterialTexture{"albedoTexture", m_albedo->view()},
            Render::MaterialTexture{"surfaceTexture", m_surfaceTexture->view()},
            Render::MaterialTexture{"poreTexture", m_poreTexture->view()},
            Render::MaterialTexture{"skinScatteringLookup", scattering}};
        const std::array samplers{
            Render::MaterialSampler{"albedoSampler", m_clamping},
            Render::MaterialSampler{"poreSampler", m_wrapping},
            Render::MaterialSampler{"lookupSampler", m_clamping}};
        return createLook(m_skinLook, "HumanSkin", textures, samplers, {}) &&
               createLook(m_eyeLook, "HumanEye", {}, {}, {});
    }

    static constexpr std::array<HairGroup, 4> SHORT_GROUPS{
        HairGroup::BROW,
        HairGroup::LASH,
        HairGroup::BEARD,
        HairGroup::BODY};

    Render::ForwardRenderer& m_renderer;
    const Render::MaterialShaderLibrary& m_library;
    Render::SceneGraph& m_scene;
    const BodySpace& m_space;
    std::unique_ptr<Follicles> m_follicles;
    std::vector<std::uint8_t> m_blush;
    std::vector<float> m_scalpThresholds;
    std::vector<float> m_beardThresholds;
    std::size_t m_headJoint = 0;
    std::size_t m_chestJoint = 0;
    std::array<std::size_t, 2> m_eyeJoints{};

    Render::Entity m_root{};
    std::vector<Render::Entity> m_joints;
    Render::SkinHandle m_bodySkin{};
    Rhi::SamplerHandle m_wrapping{};
    Rhi::SamplerHandle m_clamping{};

    SkinPainter m_painter;
    std::unique_ptr<GpuTexture> m_albedo;
    std::unique_ptr<GpuTexture> m_surfaceTexture;
    std::unique_ptr<GpuTexture> m_poreTexture;
    std::map<std::string, Wardrobe> m_wardrobe;
    std::vector<std::string> m_given;

    Look m_skinLook;
    Look m_eyeLook;

    Piece m_bodyPiece;
    Piece m_eyePiece;
    std::array<Piece, SLOTS> m_clothes;
    std::array<const ClothStyle*, SLOTS> m_shownCloth{};
    std::array<Growth, SHORT_GROUPS.size()> m_short;
    Growth m_scalp;

    BodyShape m_body;
    float m_scale = 1.0f;
    float m_lift = 0.0f;
    std::vector<SkinVertex> m_bodyVertices;
    std::vector<bool> m_covered;
    std::unique_ptr<HeadSpace> m_headSpace;
    std::map<HairStyle, std::unique_ptr<Hairdo>> m_hairdos;
    HairShade m_shade;
    HairMotion m_motion;
    /// How far the hair's guides have swung: a row per guide.
    std::unique_ptr<GpuTable> m_swing;
    std::vector<HalfTexel> m_swingTexels;
    bool m_settles = true;
    float m_scalpRoughness = 0.35f;
    float m_eyeAge = 0.0f;

    std::optional<CharacterRecipe> m_recipe;
    bool m_combsLater = false;
    bool m_paintsLater = false;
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
    const BodySpace& space) {
    auto state = std::make_unique<State>(renderer, library, scene, space);
    state->m_follicles = Follicles::create(body, space.surface().surfaceSize());
    const std::span<const std::uint8_t> blush = body.array<std::uint8_t>("surfaceBlush");
    const std::optional<std::size_t> head = space.findJoint("head");
    const std::optional<std::size_t> chest = space.findJoint("spine01");
    const std::optional<std::size_t> left = space.findJoint("eye.L");
    const std::optional<std::size_t> right = space.findJoint("eye.R");
    if (state->m_follicles == nullptr || blush.size() != space.surface().surfaceSize() || !head.has_value() ||
        !chest.has_value() || !left.has_value() || !right.has_value()) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=data");
        return nullptr;
    }
    state->m_blush.assign(blush.begin(), blush.end());
    state->m_headJoint = *head;
    state->m_chestJoint = *chest;
    state->m_eyeJoints = {*left, *right};
    state->m_body = space.shape({});
    for (const HairRoot& root : state->m_follicles->roots(HairGroup::SCALP, state->m_body)) {
        state->m_scalpThresholds.push_back(root.m_threshold);
    }
    for (const HairRoot& root : state->m_follicles->roots(HairGroup::BEARD, state->m_body)) {
        state->m_beardThresholds.push_back(root.m_threshold);
    }
    if (!state->createSkeleton() || !state->createSamplers()) {
        JUNK_LOG_ERROR(TAG, "createModelFailed: reason=device");
        return nullptr;
    }
    return std::unique_ptr<CharacterModel>(new CharacterModel(std::move(state)));
}

std::vector<std::string> CharacterModel::missingFiles(const CharacterRecipe& recipe) const {
    std::vector<std::string> wanted{std::string(SURFACE_FILE), std::string(PORE_FILE), std::string(HEAD_FILE)};
    const std::string_view style = hairFile(recipe.m_hairStyle);
    if (!style.empty()) {
        wanted.push_back(std::string(HAIR_DIRECTORY) + std::string(style) + ".mdca");
    }
    for (const SkinShare& share : skinShares(recipe)) {
        wanted.push_back(std::string(SKIN_DIRECTORY) + share.m_name + ".jpg");
    }
    for (std::size_t slot = 0; slot < SLOTS; ++slot) {
        const ClothStyle* style = m_state->clothOf(static_cast<Slot>(slot), recipe);
        if (style == nullptr) {
            continue;
        }
        const std::string stem = std::string(GARMENT_DIRECTORY) + std::string(style->m_name);
        wanted.push_back(stem + ".mdca");
        wanted.push_back(stem + "_diffuse.jpg");
        if (style->m_hasNormals) {
            wanted.push_back(stem + "_normal.jpg");
        }
    }
    std::erase_if(wanted, [&](const std::string& name) {
        return std::ranges::find(m_state->m_given, name) != m_state->m_given.end();
    });
    return wanted;
}

bool CharacterModel::addFile(std::string_view name, std::vector<std::byte> bytes) {
    bool read = false;
    if (name == SURFACE_FILE || name == PORE_FILE) {
        const std::optional<ColourImage> image = decodeImage(bytes);
        std::unique_ptr<GpuTexture> texture =
            image.has_value() ? GpuTexture::create(m_state->m_renderer.device(), name, *image, false) : nullptr;
        read = texture != nullptr;
        (name == SURFACE_FILE ? m_state->m_surfaceTexture : m_state->m_poreTexture) = std::move(texture);
    } else if (name.starts_with(SKIN_DIRECTORY) && name.ends_with(".jpg")) {
        const std::string_view file = name.substr(SKIN_DIRECTORY.size());
        m_state->m_painter.addSkin(std::string(file.substr(0, file.size() - 4)), std::move(bytes));
        read = true;
    } else if (name.starts_with(HAIR_DIRECTORY)) {
        read = m_state->addHairFile(name, std::move(bytes));
    } else if (name.starts_with(GARMENT_DIRECTORY)) {
        read = m_state->addGarmentFile(name, bytes);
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
    if (first && (!state.paintSkin(recipe) || !state.createLooks())) {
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
    if (newBody || newClothes || !sameShortHair(*before, recipe)) {
        shown = state.growShort(recipe) && shown;
    }
    state.dye(recipe);
    state.colourSkin(recipe);
    state.colourEyes(recipe);
    state.colourHair(recipe);
    if (first || (!newBody && !sameScalp(*before, recipe))) {
        shown = state.combHair(recipe) && shown;
        state.m_combsLater = false;
    } else if (newBody || clothing(*before) != clothing(recipe)) {
        state.m_combsLater = true;
    }
    state.m_paintsLater = state.m_paintsLater || (!first && !samePaint(*before, recipe));
    state.applyDetail();
    return shown;
}

bool CharacterModel::refine() {
    State& state = *m_state;
    if (!state.m_recipe.has_value()) {
        return false;
    }
    if (std::exchange(state.m_combsLater, false)) {
        if (!state.combHair(*state.m_recipe)) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=hair");
        }
        state.applyDetail();
    } else if (std::exchange(state.m_paintsLater, false)) {
        if (!state.paintSkin(*state.m_recipe)) {
            JUNK_LOG_ERROR(TAG, "refineFailed: part=skin");
        }
    }
    return state.m_combsLater || state.m_paintsLater;
}

void CharacterModel::setDetail(const ModelDetail& detail) {
    State& state = *m_state;
    const float before = state.pixels();
    const bool sameHair =
        state.m_detail.m_hair == detail.m_hair && state.m_detail.m_pixelsPerMetre == detail.m_pixelsPerMetre;
    const ModelDetail shown = std::exchange(state.m_detail, detail);
    const float ratio = state.pixels() / before;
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
    if (!state.m_swingTexels.empty()) {
        const Transform head = movedBy(state.m_headJoint);
        if (std::exchange(state.m_settles, false)) {
            state.m_motion.settle(head);
        }
        const std::array obstacles{
            HairObstacle{
                .m_skin = state.m_headSpace.get(), .m_moved = head, .m_widest = SKULL_HALF_WIDTH * state.m_scale},
            HairObstacle{
                .m_skin = state.m_headSpace.get(),
                .m_moved = movedBy(state.m_chestJoint),
                .m_highest = state.m_body.m_eyes[0].m_centre.y - 0.15f * state.m_scale,
                .m_padding = state.m_headSpace->templateClothing() * state.m_scale}};
        state.m_motion.advance(seconds, head, obstacles);
        for (std::size_t node = 0; node < state.m_swingTexels.size(); ++node) {
            const Vec3 swung = state.m_motion.swung(node);
            state.m_swingTexels[node] = {halfOf(swung.x), halfOf(swung.y), halfOf(swung.z), 0};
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

float CharacterModel::clothingDepth() const noexcept {
    return m_state->m_recipe.has_value() ? clothing(*m_state->m_recipe) * ARMS_PRESS_CLOTH : 0.0f;
}

const ModelTimings& CharacterModel::timings() const noexcept {
    return m_state->m_timings;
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
    count(state.m_scalp.m_piece);
    return triangles;
}

}  // namespace MakersDozen::Creator
