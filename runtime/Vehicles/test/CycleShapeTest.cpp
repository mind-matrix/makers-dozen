#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>

#include "Junk/Core/Aabb.h"
#include "LoosePieces.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"
#include "ShapeBounds.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Aabb;
using Junk::Core::Vec3;
using TestSupport::boundsOf;
using TestSupport::everyCycle;
using TestSupport::LoosePieces;
using TestSupport::loosePiecesOf;
using TestSupport::SampleRecipe;

/// How far apart what touches may be at each level of detail. The last level has no wires in its wheels and is left
/// out.
constexpr std::array<float, LEVEL_COUNT - 1> ROOM{0.002f, 0.004f, 0.012f, 0.035f};

/// `recipe` with the choice `index` of each kind of part, starting over where there are fewer.
VehicleRecipe withChoice(VehicleRecipe recipe, std::uint32_t index) {
    const auto choose = [&]<typename Choice>(Choice& choice) {
        choice = static_cast<Choice>(index % static_cast<std::uint32_t>(Choice::COUNT));
    };
    choose(recipe.m_handlebars);
    choose(recipe.m_windshield);
    choose(recipe.m_luggage);
    choose(recipe.m_headLamps);
    choose(recipe.m_tailLamps);
    choose(recipe.m_frontBumper);
    choose(recipe.m_cladding);
    choose(recipe.m_exhaust);
    choose(recipe.m_rim);
    choose(recipe.m_tread);
    return recipe;
}

class CycleShapeTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(CycleShapeTest, FillsItsFrameAtEveryLevel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        Aabb bounds = boundsOf(shape);
        for (std::size_t axle = 0; axle < frame.m_axleCount && shape.m_wheel.triangleCount() > 0; ++axle) {
            const Aabb wheel = boundsOf(shape.wheelAt(axle));
            const Vec3 middle = frame.wheelMiddle(axle, true);
            bounds = merge(bounds, {wheel.min + middle, wheel.max + middle});
        }
        EXPECT_NEAR(bounds.max.x, frame.m_halfWidth, 0.09f);
        EXPECT_NEAR(bounds.min.x, -frame.m_halfWidth, 0.09f);
        EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.18f);
        EXPECT_NEAR(bounds.min.z, frame.m_tail, 0.09f);
        EXPECT_NEAR(bounds.min.y, 0.0f, 0.03f);
        EXPECT_NEAR(bounds.max.y, frame.m_roofHeight, 0.18f);
    }
}

TEST_P(CycleShapeTest, HasNothingThatHangsLoose) {
    constexpr auto CHOICES = static_cast<std::uint32_t>(Rim::COUNT);
    for (std::uint32_t choice = 0; choice < CHOICES; ++choice) {
        const VehicleRecipe recipe = withChoice(GetParam().m_recipe, choice);
        const VehicleFrame frame = frameOf(recipe);
        for (std::size_t level = 0; level < ROOM.size(); ++level) {
            for (const LoosePieces& loose : loosePiecesOf(frame, shapeOf(recipe, level), ROOM[level])) {
                const Vec3 middle = center(loose.m_bounds);
                ADD_FAILURE() << "choice " << choice << ", level " << level << ": " << loose.m_triangles
                              << " triangles around " << middle.x << ", " << middle.y << ", " << middle.z;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EveryCycle, CycleShapeTest, testing::ValuesIn(everyCycle()), TestSupport::nameOf);

}  // namespace
}  // namespace MakersDozen::Vehicles
