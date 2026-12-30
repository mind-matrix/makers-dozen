#include "MakersDozen/Creator/SkinPaint.h"

#include <algorithm>
#include <functional>
#include <span>
#include <string_view>

#include "Easing.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/SurfaceLooks.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";
constexpr float YOUNG_YEARS = 25.0f;
constexpr float MIDDLE_YEARS = 50.0f;
constexpr float OLD_YEARS = 75.0f;
constexpr float SMALLEST_SHARE = 0.03f;
constexpr std::uint32_t TILE_COLUMNS = 6;
constexpr std::uint32_t TILE_ROWS = 3;
constexpr float LEAST_KEPT = 0.3f;
/// How much skin the textures of the body and of the head show from side to side, in metres.
constexpr float BODY_METRES = 2.20f;
constexpr float HEAD_METRES = 0.336f;
/// How far below the first hair to be kept a region is painted from.
constexpr float REGION_MARGIN = 0.12f;
/// The colour of the lips of fair and of dark skin.
constexpr Vec3 FAIR_LIPS{0.42f, 0.155f, 0.130f};
constexpr Vec3 DARK_LIPS{0.185f, 0.075f, 0.062f};
/// How much of its light old skin still sends back: it is paler and yellower, most of all where the sun reached it.
constexpr Vec3 AGED_LIGHT{0.965f, 0.940f, 0.900f};
/// How high the crinkles are of the oldest skin, in metres.
constexpr float CRINKLE_HEIGHT = 0.00062f;
/// How much higher skin is, in metres, that is one time brighter.
constexpr float BRIGHT_HEIGHT = 6.4e-5f;
/// How much slower veins fill as high as the head, as a share of how much work swells them.
constexpr float HEAD_HIGH = 0.9f;

/// How hair colours the scalp it grows from: everywhere, and where a single hair leaves it.
struct ScalpCover {
    float m_everywhere = 0.0f;
    float m_hairs = 0.0f;
    /// How much the hair above keeps light from the scalp.
    float m_shade = 0.0f;
};

ScalpCover scalpCover(HairStyle style) {
    switch (style) {
        case HairStyle::BALD:
            return {.m_everywhere = 0.015f, .m_hairs = 0.03f};
        case HairStyle::BUZZ:
            return {.m_everywhere = 0.88f, .m_hairs = 1.50f, .m_shade = 0.25f};
        case HairStyle::CROP:
        case HairStyle::AFRO:
            return {.m_everywhere = 0.72f, .m_hairs = 0.60f, .m_shade = 0.6f};
        case HairStyle::SIDE_PART:
        case HairStyle::SWEPT_BACK:
        case HairStyle::BOB:
        case HairStyle::LONG:
        case HairStyle::WAVY:
        case HairStyle::CURLY:
        case HairStyle::PONYTAIL:
        case HairStyle::COUNT:
            break;
    }
    return {.m_everywhere = 0.86f, .m_hairs = 0.60f, .m_shade = 1.0f};
}

/// The region a beard of `style` is grown from.
float beardRegion(BeardStyle style) {
    switch (style) {
        case BeardStyle::SHAVEN:
            return 2.0f;
        case BeardStyle::MOUSTACHE:
            return keptRegion(0.15f);
        case BeardStyle::GOATEE:
            return keptRegion(0.35f);
        case BeardStyle::STUBBLE:
        case BeardStyle::SHORT:
        case BeardStyle::FULL:
        case BeardStyle::COUNT:
            break;
    }
    return LEAST_KEPT - REGION_MARGIN;
}

/// Fills in what blood, sun and the years do to the skin of `recipe`, of its head when `isHead` says so, in a texture
/// whose texels are `metres` large.
void ageSkin(SkinPaint& paint, const CharacterRecipe& recipe, float metres, bool isHead) {
    const float years = recipe.m_ageYears;
    const float dark = skinDarkness(recipe);
    const float sun = recipe.m_sun;
    const float early = smoothstep(28.0f, 62.0f, years);
    const float aged = smoothstep(42.0f, 82.0f, years);
    const float weathered = aged * (0.35f + 0.65f * sun);
    const Vec3 pigment = skinPigment(recipe.m_skinTone);
    const Vec3 lips = FAIR_LIPS * (1.0f - dark) + DARK_LIPS * dark;
    paint.m_lips = Vec4{
        lips.x / pigment.x,
        lips.y / pigment.y,
        lips.z / pigment.z,
        (0.42f + 0.18f * recipe.m_gender) * (1.0f - 0.35f * aged)};
    paint.m_blood = Vec4{
        (0.35f + 1.3f * recipe.m_flush) * (1.0f - 0.55f * dark),
        (0.07f + 0.17f * aged) * (1.0f - 0.55f * dark),
        0.62f * smoothstep(38.0f, 76.0f, years) * (0.35f + 0.65f * sun) * (1.0f - 0.9f * dark),
        0.36f};
    paint.m_pigment = Vec4{
        sun * (0.06f + 0.10f * early) * (1.0f - 0.4f * dark),
        0.035f + 0.14f * weathered,
        0.34f * smoothstep(45.0f, 78.0f, years) * (0.3f + 0.7f * sun),
        0.30f * smoothstep(64.0f, 84.0f, years) * (1.0f - 0.6f * dark)};
    paint.m_spots = Vec4{
        0.10f * recipe.m_freckles,
        0.85f * recipe.m_freckles,
        smoothstep(40.0f, 80.0f, years) * (0.10f + 0.50f * sun) * (1.0f - 0.5f * dark),
        0.42f * smoothstep(32.0f, 74.0f, years)};
    paint.m_folds = Vec4{
        CRINKLE_HEIGHT * aged * (0.35f + 1.30f * recipe.m_wrinkles),
        0.05f + 0.30f * early * recipe.m_wrinkles,
        BRIGHT_HEIGHT / (2.0f * metres),
        muscleDefinition(recipe)};
    paint.m_grain = Vec4{
        isHead ? 0.56f + 0.24f * early - 0.16f * recipe.m_gender : 1.1f * aged,
        isHead ? 0.34f + 0.46f * aged : 0.55f + 0.40f * aged,
        0.34f,
        (isHead ? 0.07f : 0.16f) + 0.18f * weathered};
    paint.m_finish = Vec4{
        1.0f + (AGED_LIGHT.x - 1.0f) * weathered,
        1.0f + (AGED_LIGHT.y - 1.0f) * weathered,
        1.0f + (AGED_LIGHT.z - 1.0f) * weathered,
        0.33f + 0.17f * aged - 0.04f * dark};
    paint.m_veins = Vec4{veinFilling(recipe) - HEAD_HIGH * veinSwelling(recipe), 0.0f, 0.0f, 0.0f};
}

}  // namespace

std::vector<SkinShare> skinShares(const CharacterRecipe& recipe) {
    const float years = std::clamp(recipe.m_ageYears, YOUNG_YEARS, OLD_YEARS);
    const float toMiddle = std::clamp((years - YOUNG_YEARS) / (MIDDLE_YEARS - YOUNG_YEARS), 0.0f, 1.0f);
    const float toOld = std::clamp((years - MIDDLE_YEARS) / (OLD_YEARS - MIDDLE_YEARS), 0.0f, 1.0f);
    const std::array<float, 3> ages{1.0f - toMiddle, toMiddle - toOld, toOld};
    const float sum = recipe.m_african + recipe.m_asian + recipe.m_caucasian;
    const auto part = [&](float share) { return sum > 0.0f ? share / sum : 1.0f / 3.0f; };
    const std::array<float, 3> ancestries{part(recipe.m_african), part(recipe.m_asian), part(recipe.m_caucasian)};
    const std::array<float, 2> sexes{1.0f - recipe.m_gender, recipe.m_gender};
    std::vector<SkinShare> shares;
    float kept = 0.0f;
    std::uint32_t skin = 0;
    for (const float age : ages) {
        for (const float ancestry : ancestries) {
            for (const float sex : sexes) {
                const float share = age * ancestry * sex;
                if (share >= SMALLEST_SHARE) {
                    shares.push_back({.m_skin = skin, .m_share = share});
                    kept += share;
                }
                ++skin;
            }
        }
    }
    for (SkinShare& share : shares) {
        share.m_share /= kept;
    }
    std::ranges::stable_sort(shares, std::ranges::greater{}, &SkinShare::m_share);
    return shares;
}

float keptRegion(float threshold) noexcept {
    return LEAST_KEPT + (1.0f - LEAST_KEPT) * std::clamp(threshold, 0.0f, 1.0f);
}

std::unique_ptr<SkinDetails> SkinDetails::create(const ArrayFile& file) {
    const std::span<const float> shares = file.array<float>("detailShares");
    const std::span<const float> colour = file.array<float>("detailColour");
    if (shares.size() != std::size_t{SKIN_COUNT} * 3 || colour.size() != 3) {
        JUNK_LOG_ERROR(TAG, "createSkinDetailsFailed: reason=arrays");
        return nullptr;
    }
    std::unique_ptr<SkinDetails> details(new SkinDetails());
    for (std::size_t skin = 0; skin < SKIN_COUNT; ++skin) {
        details->m_shares[skin] = {shares[skin * 3], shares[skin * 3 + 1], shares[skin * 3 + 2]};
    }
    details->m_colour = {colour[0], colour[1], colour[2]};
    return details;
}

Vec3 SkinDetails::of(const std::vector<SkinShare>& shares) const {
    Vec3 sum;
    for (const SkinShare& share : shares) {
        sum = sum + m_shares[share.m_skin] * share.m_share;
    }
    return sum;
}

const Vec3& SkinDetails::colour() const noexcept {
    return m_colour;
}

MarkPaint paintFor(const SkinMark& mark, const SkinPaint& skin, const LaidMark& laid, float shape) noexcept {
    return {
        .m_skin = skin,
        .m_print = paintFor(laid.m_print, 0.0f, shape),
        .m_middle = {laid.m_middle.x, laid.m_middle.y, 0.0f, 0.0f},
        .m_stretch = Vec4::fromVec3(laid.m_stretch, 0.0f),
        .m_look = {mark.m_age, mark.m_width, static_cast<float>(mark.m_print.m_number), mark.m_pattern}};
}

float skinDarkness(const CharacterRecipe& recipe) noexcept {
    const float ancestry = recipe.m_african / std::max(recipe.m_african + recipe.m_asian + recipe.m_caucasian, 1.0e-3f);
    return std::clamp(ancestry * 0.8f + recipe.m_skinTone * 0.4f, 0.0f, 1.0f);
}

SkinPaint paintFor(
    const CharacterRecipe& recipe,
    const SkinDetails& details,
    const Creases& creases,
    const Vec3& hair,
    bool isHead,
    std::uint32_t texels) {
    SkinPaint paint;
    const std::vector<SkinShare> shares = skinShares(recipe);
    const std::size_t blended = std::min<std::size_t>(shares.size(), MOST_BLENDED);
    for (std::size_t index = 0; index < blended; ++index) {
        paint.m_tones[index] = Vec4{
            static_cast<float>(shares[index].m_skin % TILE_COLUMNS) / static_cast<float>(TILE_COLUMNS),
            static_cast<float>(shares[index].m_skin / TILE_COLUMNS) / static_cast<float>(TILE_ROWS),
            shares[index].m_share,
            0.0f};
    }
    paint.m_details = Vec4::fromVec3(details.of(shares), static_cast<float>(blended));
    paint.m_detailColour = Vec4::fromVec3(details.colour(), 0.0f);
    paint.m_hair = Vec4::fromVec3(hair, 0.0f);
    const ScalpCover cover = scalpCover(recipe.m_hairStyle);
    const float dense = 0.45f + 0.55f * recipe.m_hairDensity;
    paint.m_scalp = Vec4{
        cover.m_everywhere * dense,
        cover.m_hairs * dense,
        recipe.m_recession > 0.0f ? keptRegion(recipe.m_recession) : LEAST_KEPT - REGION_MARGIN,
        cover.m_shade};
    const float grows = 1.0f - recipe.m_gender;
    paint.m_beard = Vec4{0.20f * grows, 0.45f * grows, beardRegion(recipe.m_beardStyle), 0.35f};
    paint.m_marks = Vec4{0.34f + 0.42f * recipe.m_browThickness, 0.80f, 0.0f, 0.0f};
    const float texel = 1.0f / static_cast<float>(texels);
    paint.m_canvas = Vec4{isHead ? 1.0f : 0.0f, texel, recipe.m_veinPattern, 0.0f};
    const float metres = (isHead ? HEAD_METRES : BODY_METRES) * texel;
    ageSkin(paint, recipe, metres, isHead);
    paint.m_creases = creases.of(recipe);
    return paint;
}

bool sameColours(const SkinPaint& a, const SkinPaint& b) noexcept {
    SkinPaint other = b;
    other.m_blood.w = a.m_blood.w;
    other.m_folds = a.m_folds;
    other.m_grain.x = a.m_grain.x;
    other.m_grain.y = a.m_grain.y;
    other.m_finish.w = a.m_finish.w;
    other.m_veins = a.m_veins;
    return a == other;
}

}  // namespace MakersDozen::Creator
