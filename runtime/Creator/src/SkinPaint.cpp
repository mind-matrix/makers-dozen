#include "MakersDozen/Creator/SkinPaint.h"

#include <algorithm>
#include <functional>
#include <span>
#include <string_view>

#include "Junk/Core/Log.h"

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
/// How far below the first hair to be kept a region is painted from.
constexpr float REGION_MARGIN = 0.12f;
/// Shares of the spots in `skins/marks.png` that show at most: freckles on any skin and where skin freckles readily,
/// and the spots of old skin.
constexpr float FRECKLES_ANYWHERE = 0.055f;
constexpr float FRECKLES_AT_MOST = 0.95f;
constexpr float AGE_SPOTS = 0.018f;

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

SkinPaint paintFor(const CharacterRecipe& recipe, const SkinDetails& details, const Vec3& hair) {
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
    const float old = std::clamp((recipe.m_ageYears - 45.0f) / 40.0f, 0.0f, 1.0f);
    paint.m_marks = Vec4{
        0.20f + 0.45f * recipe.m_browThickness,
        recipe.m_freckles * FRECKLES_ANYWHERE + old * AGE_SPOTS,
        recipe.m_freckles * FRECKLES_AT_MOST,
        0.0f};
    return paint;
}

}  // namespace MakersDozen::Creator
