#include "MakersDozen/Creator/CharacterRecipe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <utility>

#include "Choices.h"

namespace MakersDozen::Creator {

namespace {

using R = CharacterRecipe;

constexpr std::array NUMBERS{
    RecipeNumber{"gender", &R::m_gender, 0.0f, 1.0f},
    RecipeNumber{"age", &R::m_ageYears, LEAST_AGE, MOST_AGE},
    RecipeNumber{"height", &R::m_heightCentimetres, 145.0f, 205.0f},
    RecipeNumber{"muscle", &R::m_muscle, 0.0f, 1.0f},
    RecipeNumber{"weight", &R::m_weight, 0.0f, 1.0f},
    RecipeNumber{"bodyFat", &R::m_bodyFat, 0.0f, 50.0f},
    RecipeNumber{"veinProminence", &R::m_veinProminence, -1.0f, 1.0f},
    RecipeNumber{"veinPattern", &R::m_veinPattern, 0.0f, 1.0f},
    RecipeNumber{"proportions", &R::m_proportions, 0.0f, 1.0f},
    RecipeNumber{"african", &R::m_african, 0.0f, 1.0f},
    RecipeNumber{"asian", &R::m_asian, 0.0f, 1.0f},
    RecipeNumber{"caucasian", &R::m_caucasian, 0.0f, 1.0f},
    RecipeNumber{"skinTone", &R::m_skinTone, -1.0f, 1.0f},
    RecipeNumber{"freckles", &R::m_freckles, 0.0f, 1.0f},
    RecipeNumber{"flush", &R::m_flush, 0.0f, 1.0f},
    RecipeNumber{"wrinkles", &R::m_wrinkles, 0.0f, 1.0f},
    RecipeNumber{"sun", &R::m_sun, 0.0f, 1.0f},
    RecipeNumber{"noseWidth", &R::m_noseWidth, -1.0f, 1.0f},
    RecipeNumber{"noseLength", &R::m_noseLength, -1.0f, 1.0f},
    RecipeNumber{"noseBridge", &R::m_noseBridge, -1.0f, 1.0f},
    RecipeNumber{"jawWidth", &R::m_jawWidth, -1.0f, 1.0f},
    RecipeNumber{"chinLength", &R::m_chinLength, -1.0f, 1.0f},
    RecipeNumber{"cheekbones", &R::m_cheekbones, -1.0f, 1.0f},
    RecipeNumber{"lipFullness", &R::m_lipFullness, -1.0f, 1.0f},
    RecipeNumber{"eyeSize", &R::m_eyeSize, -1.0f, 1.0f},
    RecipeNumber{"eyeTilt", &R::m_eyeTilt, -1.0f, 1.0f},
    RecipeNumber{"browHeight", &R::m_browHeight, -1.0f, 1.0f},
    RecipeNumber{"earSize", &R::m_earSize, -1.0f, 1.0f},
    RecipeNumber{"hairLength", &R::m_hairLength, 0.0f, 1.0f},
    RecipeNumber{"hairDensity", &R::m_hairDensity, 0.0f, 1.0f},
    RecipeNumber{"hairDarkness", &R::m_hairDarkness, 0.0f, 1.0f},
    RecipeNumber{"hairRedness", &R::m_hairRedness, 0.0f, 1.0f},
    RecipeNumber{"greying", &R::m_greying, 0.0f, 1.0f},
    RecipeNumber{"recession", &R::m_recession, 0.0f, 1.0f},
    RecipeNumber{"beardLength", &R::m_beardLength, 0.0f, 1.0f},
    RecipeNumber{"browThickness", &R::m_browThickness, 0.0f, 1.0f},
    RecipeNumber{"lashLength", &R::m_lashLength, 0.0f, 1.0f},
    RecipeNumber{"bodyHair", &R::m_bodyHair, 0.0f, 1.0f},
};

/// The garments that are designed, by the start of the names of what they are made like.
constexpr std::array DESIGNS{
    std::pair<std::string_view, GarmentDesign R::*>{"outer", &R::m_outerDesign},
    std::pair<std::string_view, GarmentDesign R::*>{"top", &R::m_topDesign},
    std::pair<std::string_view, GarmentDesign R::*>{"bottom", &R::m_bottomDesign}};

}  // namespace

std::span<const RecipeNumber> recipeNumbers() noexcept {
    return NUMBERS;
}

bool setRecipeValue(CharacterRecipe& recipe, std::string_view name, double value) noexcept {
    if (!std::isfinite(value)) {
        return false;
    }
    const auto number = std::ranges::find(NUMBERS, name, &RecipeNumber::m_name);
    if (number != NUMBERS.end()) {
        recipe.*(number->m_member) = std::clamp(static_cast<float>(value), number->m_least, number->m_most);
    } else if (name == "hairStyle") {
        recipe.m_hairStyle = choiceOf<HairStyle>(value);
    } else if (name == "beardStyle") {
        recipe.m_beardStyle = choiceOf<BeardStyle>(value);
    } else if (name == "outer") {
        recipe.m_outer = choiceOf<Outerwear>(value);
    } else if (name == "top") {
        recipe.m_top = choiceOf<TopGarment>(value);
    } else if (name == "bottom") {
        recipe.m_bottom = choiceOf<BottomGarment>(value);
    } else if (name == "footwear") {
        recipe.m_footwear = choiceOf<Footwear>(value);
    } else if (name == "eyeColour") {
        recipe.m_eyeColour = colourOf(value);
    } else if (const auto tattoo = numberedName(name, "tattoo", recipe.m_tattoos.size()); tattoo.has_value()) {
        return setMarkValue(recipe.m_tattoos[tattoo->m_index], tattoo->m_part, value);
    } else if (const auto scar = numberedName(name, "scar", recipe.m_scars.size()); scar.has_value()) {
        return setMarkValue(recipe.m_scars[scar->m_index], scar->m_part, value);
    } else if (const auto worn = numberedName(name, "accessory", recipe.m_accessories.size()); worn.has_value()) {
        return setAccessoryValue(recipe.m_accessories[worn->m_index], worn->m_part, value);
    } else if (const auto own = numberedName(name, "garment", recipe.m_garments.size()); own.has_value()) {
        if (own->m_part != "Tint") {
            return false;
        }
        recipe.m_garments[own->m_index].m_tint = colourOf(value);
    } else {
        return std::ranges::any_of(DESIGNS, [&](const auto& design) {
            const auto& [garment, member] = design;
            return name.starts_with(garment) && setDesignValue(recipe.*member, name.substr(garment.size()), value);
        });
    }
    return true;
}

std::string garmentFile(std::string_view name) {
    return "clothes/" + std::string(name) + ".mdca";
}

TopGarment wornTop(const CharacterRecipe& recipe) noexcept {
    const bool mayBeBare = recipe.m_gender <= BARE_CHEST_GENDER;
    return recipe.m_top == TopGarment::NONE && !mayBeBare ? TopGarment::TEE : recipe.m_top;
}

BottomGarment wornBottom(const CharacterRecipe& recipe) noexcept {
    const bool fitsUnderDress =
        recipe.m_bottom == BottomGarment::LEGGINGS || recipe.m_bottom == BottomGarment::SLIM_JEANS;
    return recipe.m_top == TopGarment::DRESS && !fitsUnderDress ? BottomGarment::CYCLING_SHORTS : recipe.m_bottom;
}

}  // namespace MakersDozen::Creator
