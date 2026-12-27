#pragma once

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles::TestSupport {

/// A recipe and what to call it in the name of a test.
struct SampleRecipe {
    std::string m_name{};
    VehicleRecipe m_recipe{};
};

/// The usual vehicle of `style`.
[[nodiscard]] inline VehicleRecipe usual(BodyStyle style) {
    VehicleRecipe recipe;
    recipe.m_body = style;
    return recipe;
}

/// For every body style: the usual vehicle, and those with all numbers at their least and at their most.
[[nodiscard]] inline std::vector<SampleRecipe> everyStyle() {
    static constexpr std::array<const char*, static_cast<std::size_t>(BodyStyle::COUNT)> NAMES{
        "Coupe", "Saloon", "Hatchback", "Estate", "OffRoader", "Pickup", "Van", "Lorry"};
    std::vector<SampleRecipe> samples;
    for (std::size_t style = 0; style < NAMES.size(); ++style) {
        const VehicleRecipe recipe = usual(static_cast<BodyStyle>(style));
        VehicleRecipe least = recipe;
        VehicleRecipe most = recipe;
        for (const RecipeNumber& number : recipeNumbers()) {
            least.*(number.m_member) = number.m_least;
            most.*(number.m_member) = number.m_most;
        }
        samples.push_back({std::string("Usual") + NAMES[style], recipe});
        samples.push_back({std::string("Least") + NAMES[style], least});
        samples.push_back({std::string("Most") + NAMES[style], most});
    }
    return samples;
}

/// The part of the name of a test that `everyStyle` runs.
[[nodiscard]] inline std::string nameOf(const testing::TestParamInfo<SampleRecipe>& info) {
    return info.param.m_name;
}

}  // namespace MakersDozen::Vehicles::TestSupport
