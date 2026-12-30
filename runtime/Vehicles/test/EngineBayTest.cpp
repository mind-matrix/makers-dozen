#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#include "Hull.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Vec3.h"
#include "LoosePieces.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "ShapeBounds.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Aabb;
using Junk::Core::Vec3;
using TestSupport::boundsOf;
using TestSupport::LoosePieces;
using TestSupport::loosePiecesOf;

constexpr auto ENGINES = static_cast<std::uint32_t>(Engine::COUNT);
constexpr auto CARS = static_cast<std::uint32_t>(BodyStyle::SCOOTER);
constexpr std::size_t LEVELS = FIRST_WHOLE_LEVEL;

/// Where every number of a recipe is.
enum class Numbers : std::uint32_t {
    USUAL,
    LEAST,
    MOST,
    COUNT,
};

struct BayCase {
    BodyStyle m_body{};
    Engine m_engine{};
    Numbers m_numbers{};
};

VehicleRecipe recipeOf(const BayCase& bay) {
    VehicleRecipe recipe;
    recipe.m_body = bay.m_body;
    recipe.m_engine = bay.m_engine;
    recipe.m_steersFromRight = bay.m_numbers == Numbers::LEAST;
    for (const RecipeNumber& number : recipeNumbers()) {
        if (bay.m_numbers != Numbers::USUAL) {
            EXPECT_TRUE(setRecipeValue(
                recipe, number.m_name, bay.m_numbers == Numbers::LEAST ? number.m_least : number.m_most));
        }
    }
    return recipe;
}

std::vector<BayCase> everyBay() {
    std::vector<BayCase> bays;
    for (std::uint32_t body = 0; body < CARS; ++body) {
        for (std::uint32_t engine = 0; engine < ENGINES; ++engine) {
            for (std::uint32_t numbers = 0; numbers < static_cast<std::uint32_t>(Numbers::COUNT); ++numbers) {
                bays.push_back(
                    {static_cast<BodyStyle>(body), static_cast<Engine>(engine), static_cast<Numbers>(numbers)});
            }
        }
    }
    return bays;
}

std::string nameOf(const testing::TestParamInfo<BayCase>& info) {
    return "Body" + std::to_string(static_cast<std::uint32_t>(info.param.m_body)) + "Engine" +
           std::to_string(static_cast<std::uint32_t>(info.param.m_engine)) + "Numbers" +
           std::to_string(static_cast<std::uint32_t>(info.param.m_numbers));
}

class EngineBayTest : public testing::TestWithParam<BayCase> {};

TEST_P(EngineBayTest, HoldsEverythingInIt) {
    constexpr std::array<float, LEVELS> ROOM{0.002f, 0.004f};
    const VehicleRecipe recipe = recipeOf(GetParam());
    for (std::size_t level = 0; level < LEVELS; ++level) {
        VehicleShape bay;
        bay.m_parts[static_cast<std::size_t>(Part::ENGINE)] = shapeOf(recipe, level)[Part::ENGINE];
        ASSERT_GT(bay[Part::ENGINE].m_solid.triangleCount(), 0U);
        for (const LoosePieces& loose : loosePiecesOf(frameOf(recipe), bay, ROOM[level])) {
            const Vec3 middle = center(loose.m_bounds);
            ADD_FAILURE() << "level " << level << ": " << loose.m_triangles << " triangles around " << middle.x << ", "
                          << middle.y << ", " << middle.z;
        }
    }
}

TEST_P(EngineBayTest, FitsBelowTheShutBonnet) {
    constexpr float LINING = 0.013f;
    const VehicleRecipe recipe = recipeOf(GetParam());
    const Hull hull(frameOf(recipe));
    const float nose = hull.edge(0.0f).z - 0.01f;
    for (std::size_t level = 0; level < LEVELS; ++level) {
        SCOPED_TRACE(level);
        float least = 1.0f;
        const VehicleShape shape = shapeOf(recipe, level);
        for (const ShapeVertex& vertex : shape[Part::ENGINE].m_solid.m_vertices) {
            const Vec3& at = vertex.m_position;
            const float across = std::abs(at.x);
            if (at.z < nose && across < hull.edgeAt(std::min(at.z, hull.noseCorner()))) {
                least = std::min(least, hull.coverHeight(across, at.z) - at.y);
            }
        }
        EXPECT_GT(least, LINING);
    }
}

TEST_P(EngineBayTest, IsBetweenTheWallsOfItsBody) {
    const VehicleRecipe recipe = recipeOf(GetParam());
    const VehicleFrame frame = frameOf(recipe);
    const Hull hull(frame);
    const VehicleShape shape = shapeOf(recipe, 0);
    for (const ShapeVertex& vertex : shape[Part::ENGINE].m_solid.m_vertices) {
        const Vec3& at = vertex.m_position;
        ASSERT_GT(at.y, 0.5f * frame.m_sill) << at.x << ", " << at.z;
        ASSERT_LT(std::abs(at.x), hull.insideAt(at.z, at.y)) << at.y << ", " << at.z;
    }
}

INSTANTIATE_TEST_SUITE_P(EveryBay, EngineBayTest, testing::ValuesIn(everyBay()), nameOf);

TEST(EngineTest, IsLeftOutOfTheTrianglesOfAShutVehicle) {
    const VehicleRecipe recipe;
    const VehicleFrame frame = frameOf(recipe);
    for (std::size_t level = 0; level < LEVELS; ++level) {
        SCOPED_TRACE(level);
        VehicleShape shape = shapeOf(recipe, level);
        const std::size_t shut = shape.triangleCount(frame);
        EXPECT_EQ(shape.coveredTriangleCount(), shape[Part::ENGINE].m_solid.triangleCount());
        shape.m_parts[static_cast<std::size_t>(Part::ENGINE)] = {};
        EXPECT_EQ(shape.triangleCount(frame), shut);
        EXPECT_EQ(shape.coveredTriangleCount(), 0U);
    }
}

TEST(EngineTest, HasFewerTrianglesAtTheSecondLevel) {
    for (std::uint32_t engine = 0; engine < ENGINES; ++engine) {
        SCOPED_TRACE(engine);
        const VehicleRecipe recipe{.m_engine = static_cast<Engine>(engine)};
        const std::size_t finest = shapeOf(recipe, 0).coveredTriangleCount();
        EXPECT_LT(finest, 40'000U);
        EXPECT_LT(2 * shapeOf(recipe, 1).coveredTriangleCount(), finest);
        EXPECT_EQ(shapeOf(recipe, 2).coveredTriangleCount(), 0U);
    }
}

TEST(EngineTest, IsDifferentForEveryChoice) {
    std::vector<std::size_t> counts;
    for (std::uint32_t engine = 0; engine < ENGINES; ++engine) {
        counts.push_back(shapeOf({.m_engine = static_cast<Engine>(engine)}, 0).coveredTriangleCount());
    }
    std::ranges::sort(counts);
    EXPECT_EQ(std::ranges::adjacent_find(counts), counts.end());
}

TEST(EngineTest, ReachesFromTheCabinToTheNose) {
    for (std::uint32_t body = 0; body < CARS; ++body) {
        SCOPED_TRACE(body);
        const VehicleRecipe recipe{.m_body = static_cast<BodyStyle>(body)};
        const VehicleFrame frame = frameOf(recipe);
        const Aabb bay = boundsOf(shapeOf(recipe, 0)[Part::ENGINE].m_solid);
        EXPECT_LT(bay.min.z, frame.m_cowl + 0.05f);
        EXPECT_GT(bay.max.z, Hull(frame).edge(0.0f).z - 0.02f);
        EXPECT_LT(bay.min.y, 0.45f * (bay.max.y + frame.m_sill));
    }
}

}  // namespace
}  // namespace MakersDozen::Vehicles
