#include "MakersDozen/Creator/SurfaceLooks.h"

#include <algorithm>
#include <cmath>

#include "Easing.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/SkinPaint.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr Vec3 GREY_HAIR{0.50f, 0.49f, 0.475f};
/// How many times the grain of the skin repeats across the texture of the body, and how steep its pits and furrows are
/// at most.
constexpr float GRAIN_METRES = 0.031f;
constexpr float HEAD_METRES = 0.95f;
constexpr float BODY_METRES = 2.20f;
constexpr float PIT_SLOPE = 0.34f;
constexpr float FURROW_SLOPE = 0.30f;
constexpr float CRINKLE_SLOPE = 0.62f;
constexpr float CRINKLES_FROM = 42.0f;
constexpr float CRINKLES_AT = 82.0f;
/// Tells the veins of the white of the eye apart.
constexpr float EYE_SEED = 3.7f;
/// How strongly a garment's normal texture shows.
constexpr float FOLD_STRENGTH = 0.9f;
/// How much light most materials mirror when seen straight on.
constexpr float PLAIN_REFLECTANCE = 0.04f;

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

}  // namespace

Vec3 skinPigment(float tone) noexcept {
    constexpr Vec3 ABSORBS{0.62f, 1.00f, 1.42f};
    const float amount = tone > 0.0f ? tone * 1.15f : tone * 0.34f;
    return {std::exp(-ABSORBS.x * amount), std::exp(-ABSORBS.y * amount), std::exp(-ABSORBS.z * amount)};
}

SkinLook skinLook(const CharacterRecipe& recipe, bool isHead) {
    const float crinkled =
        smoothstep(CRINKLES_FROM, CRINKLES_AT, recipe.m_ageYears) * (0.35f + 0.65f * recipe.m_wrinkles);
    const float dark = skinDarkness(recipe);
    return {
        .m_pigment = Vec4::fromVec3(skinPigment(recipe.m_skinTone), 1.0f - 0.65f * dark),
        .m_relief =
            {isHead ? PIT_SLOPE : CRINKLE_SLOPE * crinkled,
             FURROW_SLOPE,
             (isHead ? HEAD_METRES : BODY_METRES) / GRAIN_METRES,
             muscleDefinition(recipe)},
        .m_surface = {1.0f, 1.0f, 0.0f, 0.0f},
        .m_veins = {veinFilling(recipe), veinSwelling(recipe), 0.0f, 1.0f - 0.85f * dark}};
}

EyeLook eyeLook(const CharacterRecipe& recipe) {
    const Vec3 iris = linearColour(recipe.m_eyeColour);
    const float age = std::clamp((recipe.m_ageYears - 30.0f) / 60.0f, 0.0f, 1.0f);
    return {
        .m_iris = Vec4::fromVec3(iris * 0.62f + Vec3{0.026f, 0.012f, 0.005f}, 0.36f - 0.07f * age),
        .m_lids = {0.0f, 0.0f, age, EYE_SEED}};
}

ClothLook clothLook(const FabricLook& cloth, float side, float darkness) {
    return {
        .m_weave = {cloth.m_roughness, cloth.m_fibres, side / cloth.m_tileMetres, cloth.m_depth},
        .m_finish = {cloth.m_reflectance, darkness, FOLD_STRENGTH, cloth.m_fading}};
}

ClothLook picturedLook(std::uint32_t tint) {
    return {
        .m_weave = {0.0f, 0.0f, 1.0f, 0.0f},
        .m_finish = {PLAIN_REFLECTANCE, 0.0f, 1.0f, 0.0f},
        .m_tint = Vec4::fromVec3(linearColour(tint), 1.0f)};
}

HairInks hairInks(const CharacterRecipe& recipe) {
    const float darkness = recipe.m_hairDarkness;
    const float redness = recipe.m_hairRedness;
    const Vec3 colour = hairColour(darkness, redness);
    return {
        .m_root = colour * 0.86f,
        .m_tip = hairColour(darkness * 0.90f, redness),
        .m_brow = hairColour(std::clamp(darkness * 0.86f + 0.13f, 0.0f, 0.965f), redness * 0.7f),
        .m_lash = hairColour(std::clamp(darkness * 0.32f + 0.68f, 0.0f, 0.99f), 0.2f),
        .m_beard = hairColour(darkness * 0.96f, std::min(redness * 1.25f + 0.05f, 1.0f)),
        .m_body = colour,
        .m_grey = GREY_HAIR,
        .m_greying = recipe.m_greying};
}

}  // namespace MakersDozen::Creator
