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

/// For the body styles from `first` to the one before `end`: the usual vehicle, and those with all numbers at their
/// least and at their most.
[[nodiscard]] inline std::vector<SampleRecipe> stylesBetween(BodyStyle first, BodyStyle end) {
    static constexpr std::array<const char*, static_cast<std::size_t>(BodyStyle::COUNT)> NAMES{
        "Coupe",
        "Saloon",
        "Hatchback",
        "Estate",
        "OffRoader",
        "Pickup",
        "Van",
        "Lorry",
        "Scooter",
        "RacingBike",
        "DirtBike",
        "QuadBike",
        "Bicycle",
        "RowingBoat",
        "Kayak",
        "JetSki",
        "InflatableBoat",
        "MotorBoat",
        "SailingDinghy",
        "Catamaran",
        "SailingYacht",
        "LightHelicopter",
        "TransportHelicopter",
        "Airliner",
        "RegionalAirliner",
        "Fighter",
        "TwinFighter",
        "Floatplane",
        "FlyingBoat"};
    std::vector<SampleRecipe> samples;
    for (auto style = static_cast<std::size_t>(first); style < static_cast<std::size_t>(end); ++style) {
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

[[nodiscard]] inline std::vector<SampleRecipe> everyStyle() {
    return stylesBetween(BodyStyle::COUPE, BodyStyle::COUNT);
}

[[nodiscard]] inline std::vector<SampleRecipe> everyStyleWithWheels() {
    return stylesBetween(BodyStyle::COUPE, BodyStyle::ROWING_BOAT);
}

/// The styles with a cabin.
[[nodiscard]] inline std::vector<SampleRecipe> everyCar() {
    return stylesBetween(BodyStyle::COUPE, BodyStyle::SCOOTER);
}

/// The styles that are ridden.
[[nodiscard]] inline std::vector<SampleRecipe> everyCycle() {
    return stylesBetween(BodyStyle::SCOOTER, BodyStyle::ROWING_BOAT);
}

/// The boats.
[[nodiscard]] inline std::vector<SampleRecipe> everyBoat() {
    return stylesBetween(BodyStyle::ROWING_BOAT, BodyStyle::LIGHT_HELICOPTER);
}

/// The styles that fly.
[[nodiscard]] inline std::vector<SampleRecipe> everyAircraft() {
    return stylesBetween(BodyStyle::LIGHT_HELICOPTER, BodyStyle::COUNT);
}

/// The part of the name of a test that runs with a `SampleRecipe`.
[[nodiscard]] inline std::string nameOf(const testing::TestParamInfo<SampleRecipe>& info) {
    return info.param.m_name;
}

}  // namespace MakersDozen::Vehicles::TestSupport
