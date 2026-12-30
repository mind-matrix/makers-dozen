#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "MakersDozen/Creator/GarmentDesign.h"
#include "MakersDozen/Creator/SkinMark.h"
#include "MakersDozen/Creator/WornAccessory.h"

namespace MakersDozen::Creator {

/// How the hair on the head is cut and combed.
enum class HairStyle : std::uint32_t {
    BALD,
    BUZZ,
    CROP,
    SIDE_PART,
    SWEPT_BACK,
    BOB,
    LONG,
    WAVY,
    CURLY,
    AFRO,
    PONYTAIL,
    COUNT,
};

/// Which parts of the beard grow, and how they are kept.
enum class BeardStyle : std::uint32_t {
    SHAVEN,
    STUBBLE,
    MOUSTACHE,
    GOATEE,
    SHORT,
    FULL,
    COUNT,
};

/// What covers the chest. `NONE` is worn as `TEE` by a body whose gender is above `BARE_CHEST_GENDER`.
enum class TopGarment : std::uint32_t {
    NONE,
    TEE,
    FITTED_TEE,
    CROP_TOP,
    SLEEVELESS_TOP,
    LONG_SLEEVED_TEE,
    SWEATER,
    SHIRT,
    BLOUSE,
    DRESS,
    COUNT,
};

/// What is worn open over the top, or over a bare chest where that may be bare.
enum class Outerwear : std::uint32_t {
    NONE,
    FIELD_JACKET,
    COAT,
    SUIT_JACKET,
    GILET,
    WAISTCOAT,
    COUNT,
};

/// What covers the hips. Something always does; `wornBottom` tells what goes under a dress.
enum class BottomGarment : std::uint32_t {
    JEANS,
    SLIM_JEANS,
    LEGGINGS,
    CYCLING_SHORTS,
    SKIRT,
    LONG_SKIRT,
    DENIM_SHORTS,
    SPORT_SHORTS,
    SUIT_TROUSERS,
    COUNT,
};

/// What covers the feet.
enum class Footwear : std::uint32_t {
    BAREFOOT,
    LEATHER_SHOES,
    TRAINERS,
    COUNT,
};

/// The highest gender at which a character may go without a top.
inline constexpr float BARE_CHEST_GENDER = 0.3f;
inline constexpr float LEAST_AGE = 18.0f;
inline constexpr float MOST_AGE = 90.0f;
inline constexpr std::size_t MOST_TATTOOS = 12;
inline constexpr std::size_t MOST_SCARS = 8;
inline constexpr std::size_t MOST_ACCESSORIES = 16;
/// The most garments of its own that a game can put on a character at once.
inline constexpr std::size_t MOST_OWN_GARMENTS = 8;

/// A garment that a game brought, made by `training/creator_export/creator_kit.py garment`.
struct OwnGarment {
    /// The name of its file, `clothes/<name>.mdca`; empty for none.
    std::string m_name{};
    /// What its colours are multiplied by, as 0xRRGGBB, encoded as sRGB.
    std::uint32_t m_tint = 0xFFFFFF;

    friend bool operator==(const OwnGarment&, const OwnGarment&) = default;
};

/// Everything that makes a character: an adult's body, face, skin, hair and clothes. Plain values in the units their
/// names give; the rest run from 0 to 1.
struct CharacterRecipe {
    /// 0 is male, 1 is female.
    float m_gender = 0.0f;
    float m_ageYears = 28.0f;
    float m_heightCentimetres = 178.0f;
    float m_muscle = 0.62f;
    float m_weight = 0.45f;
    /// In percent of the body's mass. 0 stands for what is usual for such a body, as `usualBodyFat` tells.
    float m_bodyFat = 0.0f;
    /// From -1 to 1: how much finer or more prominent the veins are than is usual for such a body.
    float m_veinProminence = 0.0f;
    /// Which way the veins run, which differs from person to person like a fingerprint. Close numbers are not alike.
    float m_veinPattern = 0.5f;
    /// From uncommon to ideal proportions.
    float m_proportions = 0.7f;
    /// Shares of ancestry; only their ratios matter.
    float m_african = 0.0f;
    float m_asian = 0.0f;
    float m_caucasian = 1.0f;

    /// From -1 to 1: how much fairer or darker the skin is than its ancestry's.
    float m_skinTone = 0.0f;
    float m_freckles = 0.0f;
    float m_flush = 0.35f;
    float m_wrinkles = 0.5f;
    /// How much sun the skin has seen over the years, which tans it, spots it and ages it where no clothes cover it.
    float m_sun = 0.45f;

    /// From -1 to 1, 0 being the body's own face.
    float m_noseWidth = 0.0f;
    float m_noseLength = 0.0f;
    float m_noseBridge = 0.0f;
    float m_jawWidth = 0.0f;
    float m_chinLength = 0.0f;
    float m_cheekbones = 0.0f;
    float m_lipFullness = 0.0f;
    float m_eyeSize = 0.0f;
    float m_eyeTilt = 0.0f;
    float m_browHeight = 0.0f;
    float m_earSize = 0.0f;

    HairStyle m_hairStyle = HairStyle::SIDE_PART;
    float m_hairLength = 0.5f;
    float m_hairDensity = 0.85f;
    /// From fair to black.
    float m_hairDarkness = 0.72f;
    float m_hairRedness = 0.25f;
    float m_greying = 0.0f;
    float m_recession = 0.0f;
    BeardStyle m_beardStyle = BeardStyle::STUBBLE;
    float m_beardLength = 0.4f;
    float m_browThickness = 0.6f;
    float m_lashLength = 0.5f;
    float m_bodyHair = 0.35f;

    /// As 0xRRGGBB, encoded as sRGB.
    std::uint32_t m_eyeColour = 0x6B8FA8;

    Outerwear m_outer = Outerwear::NONE;
    TopGarment m_top = TopGarment::TEE;
    BottomGarment m_bottom = BottomGarment::JEANS;
    Footwear m_footwear = Footwear::TRAINERS;
    GarmentDesign m_outerDesign{};
    GarmentDesign m_topDesign{};
    GarmentDesign m_bottomDesign{
        .m_fabric = Fabric::DENIM,
        .m_colour = 0x34425C,
        .m_trimColour = 0x34425C,
        .m_sleeveColour = 0x34425C};

    /// Those in front lie under those behind them, and scars lie over tattoos. A mark whose print has the number 0 is
    /// not there.
    std::array<SkinMark, MOST_TATTOOS> m_tattoos{};
    std::array<SkinMark, MOST_SCARS> m_scars{};
    /// `wornTogether` tells which of them are worn.
    std::array<WornAccessory, MOST_ACCESSORIES> m_accessories{};
    /// What the game adds to these clothes; see `outfitOf` for how they go together.
    std::array<OwnGarment, MOST_OWN_GARMENTS> m_garments{};

    friend bool operator==(const CharacterRecipe&, const CharacterRecipe&) = default;
};

/// A number of a recipe an application can offer to change.
struct RecipeNumber {
    std::string_view m_name{};
    float CharacterRecipe::*m_member = nullptr;
    float m_least = 0.0f;
    float m_most = 1.0f;
};

/// Every number of a recipe, by name.
[[nodiscard]] std::span<const RecipeNumber> recipeNumbers() noexcept;

/// Sets what `name` names in `recipe` to `value`, brought into its range: a number (`recipeNumbers`); a style as the
/// value of its enumerator (`hairStyle`, `beardStyle`, `outer`, `top`, `bottom`, `footwear`); the colour `eyeColour`
/// as 0xRRGGBB; what `setDesignValue` names of the design of the outerwear, the top or the bottom (such as
/// `outerColour` or `bottomPattern`); what `setMarkValue` names of a tattoo or a scar, which are counted from 1 (such
/// as `tattoo1`, its picture, or `scar2Place`); or what `setAccessoryValue` names of an accessory (such as `accessory1`
/// or `accessory3Size`); or the tint of a garment that a game brought (`garment1Tint`). Returns `false`, changing
/// nothing, for another name or a value that is not finite.
[[nodiscard]] bool setRecipeValue(CharacterRecipe& recipe, std::string_view name, double value) noexcept;

/// The file of the garment `name` that a game brought, relative to the folder of the creator's data.
[[nodiscard]] std::string garmentFile(std::string_view name);

/// The top `recipe` wears, given the rule at `TopGarment::NONE`.
[[nodiscard]] TopGarment wornTop(const CharacterRecipe& recipe) noexcept;

/// The bottom `recipe` wears: under a dress, `CYCLING_SHORTS` unless the one it names fits there.
[[nodiscard]] BottomGarment wornBottom(const CharacterRecipe& recipe) noexcept;

}  // namespace MakersDozen::Creator
