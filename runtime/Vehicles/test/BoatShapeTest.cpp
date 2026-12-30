#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <vector>

#include "BoatPlan.h"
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
using TestSupport::everyBoat;
using TestSupport::LoosePieces;
using TestSupport::loosePiecesOf;
using TestSupport::piecesInsideOut;
using TestSupport::SampleRecipe;

/// How far apart what touches may be at each level of detail. The last level has no rods and is left out.
constexpr std::array<float, LEVEL_COUNT - 1> ROOM{0.003f, 0.006f, 0.020f, 0.035f};

/// How far a motor hangs over the stern, and how far a keel or a rudder reaches below the hull.
constexpr float MOTOR_REACH = 0.70f;
constexpr float KEEL_DEPTH = 1.05f;

/// `recipe` with the choice `index` of each kind of part, starting over where there are fewer.
VehicleRecipe withChoice(VehicleRecipe recipe, std::uint32_t index) {
    const auto choose = [&]<typename Choice>(Choice& choice) {
        choice = static_cast<Choice>(index % static_cast<std::uint32_t>(Choice::COUNT));
    };
    choose(recipe.m_hullSkin);
    choose(recipe.m_deck);
    choose(recipe.m_motor);
    choose(recipe.m_canopy);
    return recipe;
}

/// The bounds of `shape` without its oars.
Aabb boundsWithoutOars(const VehicleShape& shape) {
    Aabb bounds;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        const auto its = static_cast<Part>(part);
        if (its != Part::OAR_LEFT && its != Part::OAR_RIGHT) {
            bounds = merge(bounds, boundsOf(shape.m_parts[part].m_solid));
        }
    }
    return bounds;
}

/// A triangle of a mesh and the way it faces.
struct Facet {
    std::array<Vec3, 3> m_corners{};
    Vec3 m_normal{};
};

std::vector<Facet> facetsOf(const VehicleShape& shape) {
    std::vector<Facet> facets;
    for (const ShapePart& part : shape.m_parts) {
        const ShapeMesh& mesh = part.m_solid;
        for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
            Facet facet;
            for (std::size_t corner = 0; corner < 3; ++corner) {
                facet.m_corners[corner] = mesh.m_vertices[mesh.m_indices[first + corner]].m_position;
            }
            const auto& [a, b, c] = facet.m_corners;
            facet.m_normal = cross(b - a, c - a);
            facets.push_back(facet);
        }
    }
    return facets;
}

/// How far along `way` from `start` the line through it meets `facet`.
std::optional<float> meets(const Facet& facet, const Vec3& start, const Vec3& way) {
    const float across = dot(facet.m_normal, way);
    if (std::abs(across) < 1.0e-9f) {
        return std::nullopt;
    }
    const float away = dot(facet.m_corners[0] - start, facet.m_normal) / across;
    const Vec3 at = start + way * away;
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const Vec3& from = facet.m_corners[corner];
        const Vec3 side = facet.m_corners[(corner + 1) % 3] - from;
        if (dot(cross(side, at - from), facet.m_normal) < 0.0f) {
            return std::nullopt;
        }
    }
    return away;
}

/// Whether the first surface that one sees from `start` along `way` faces the other way, so that it is not drawn.
bool showsInside(const std::vector<Facet>& facets, const Vec3& start, const Vec3& way) {
    float nearest = 1.0e6f;
    bool isInside = false;
    for (const Facet& facet : facets) {
        const std::optional<float> away = meets(facet, start, way);
        if (away.has_value() && *away > 0.0f && *away < nearest) {
            nearest = *away;
            isInside = dot(facet.m_normal, way) > 0.0f;
        }
    }
    return isInside;
}

class BoatShapeTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(BoatShapeTest, FillsItsFrameAtEveryLevel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const float mast = frame.m_boat.m_mastTop.y;
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const Aabb bounds = boundsWithoutOars(shapeOf(GetParam().m_recipe, level));
        EXPECT_NEAR(bounds.max.x, frame.m_halfWidth, 0.20f);
        EXPECT_NEAR(bounds.min.x, -frame.m_halfWidth, 0.20f);
        EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.15f);
        EXPECT_LT(bounds.min.z, frame.m_tail + 0.05f);
        EXPECT_GT(bounds.min.z, frame.m_tail - MOTOR_REACH);
        EXPECT_LT(bounds.min.y, frame.m_bottom + 0.02f);
        EXPECT_GT(bounds.min.y, frame.m_bottom - KEEL_DEPTH);
        EXPECT_NEAR(bounds.max.y, std::max(frame.m_roofHeight, mast), 0.30f);
    }
}

TEST_P(BoatShapeTest, HasNothingThatHangsLoose) {
    constexpr auto CHOICES = static_cast<std::uint32_t>(Canopy::COUNT) * 2;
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

TEST_P(BoatShapeTest, HidesItsInsideFromAllSides) {
    constexpr float FAR = 9.0f;
    const BoatPlan plan = boatPlanOf(GetParam().m_recipe);
    const BoatHull& hull = plan.m_hull;
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const std::vector<Facet> facets = facetsOf(shapeOf(GetParam().m_recipe, level));
        for (const float along : {0.07f, 0.23f, 0.41f, 0.58f, 0.77f, 0.91f}) {
            for (const float around : {0.21f, 0.37f, 0.63f}) {
                const Vec3 at = hull.at(along, around);
                EXPECT_FALSE(showsInside(facets, at + Vec3{FAR, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}))
                    << at.x << ' ' << at.y << ' ' << at.z;
                EXPECT_FALSE(showsInside(facets, at + Vec3{-2.0f * at.x - FAR, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}))
                    << at.x << ' ' << at.y << ' ' << at.z;
            }
        }
        const Vec3 stern = hull.at(0.0f, 0.3f);
        const Vec3 keel = hull.at(0.0f, 1.0f);
        for (const float up : {0.15f, 0.45f, 0.85f}) {
            const float height = std::lerp(keel.y, stern.y, up);
            const float half = hull.halfWidthAt(height, stern.z + 0.01f) - hull.aside();
            for (const float aside : {-0.87f, -0.52f, -0.11f, 0.13f, 0.49f, 0.83f}) {
                const float side = aside < 0.0f && hull.aside() > 0.0f ? -1.0f : 1.0f;
                const Vec3 start{side * hull.aside() + aside * half, height, stern.z - FAR};
                EXPECT_FALSE(showsInside(facets, start, {0.0f, 0.0f, 1.0f})) << start.x << ' ' << start.y;
            }
        }
    }
}

TEST_P(BoatShapeTest, HasNoPieceInsideOut) {
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        for (const Vec3& at : piecesInsideOut(shapeOf(GetParam().m_recipe, level))) {
            ADD_FAILURE() << level << ": " << at.x << ' ' << at.y << ' ' << at.z;
        }
    }
}

TEST_P(BoatShapeTest, KeepsItsSeatsInsideOfItsHull) {
    const BoatHull& hull = boatPlanOf(GetParam().m_recipe).m_hull;
    const float highest = hull.sheer(0.5f).y;
    for (const std::size_t level : {std::size_t{0}, std::size_t{1}}) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        for (const ShapeVertex& vertex : shape[Part::BODY].m_solid.m_vertices) {
            const Vec3& at = vertex.m_position;
            if (vertex.m_finish == Finish::SEAT && at.y < highest) {
                EXPECT_LE(std::abs(at.x), hull.halfWidthAt(at.y, at.z) + 0.005f)
                    << level << ": " << at.x << ' ' << at.y << ' ' << at.z;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(EveryBoat, BoatShapeTest, testing::ValuesIn(everyBoat()), TestSupport::nameOf);

class BoatRigTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(BoatRigTest, HasWhatItIsDrivenWith) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const BodyStyle style = GetParam().m_recipe.m_body;
    EXPECT_EQ(rig[Part::BOOM].m_isThere, isSailed(style));
    EXPECT_EQ(rig[Part::MAINSAIL].m_isThere, isSailed(style));
    EXPECT_EQ(rig[Part::JIB].m_isThere, isSailed(style));
    EXPECT_EQ(rig[Part::MAINSHEET].m_isThere, isSailed(style));
    EXPECT_EQ(rig[Part::OAR_LEFT].m_isThere, isRowed(style));
    EXPECT_EQ(rig[Part::OAR_RIGHT].m_isThere, style == BodyStyle::ROWING_BOAT);
    EXPECT_EQ(rig[Part::RUDDER_RIGHT].m_isThere, style == BodyStyle::CATAMARAN);
    EXPECT_NE(isRowed(style), rig[Part::RUDDER].m_isThere || rig[Part::OUTBOARD].m_isThere);
    EXPECT_EQ(rig.m_stroke != StrokeKind::NONE, isRowed(style));
}

TEST_P(BoatRigTest, TurnsItsPartsWhereTheyAreJoined) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 0);
    for (const Part part : {Part::OUTBOARD, Part::RUDDER, Part::RUDDER_RIGHT, Part::BOOM, Part::JIB, Part::OAR_LEFT}) {
        if (rig[part].m_isThere) {
            SCOPED_TRACE(static_cast<int>(part));
            EXPECT_NEAR(length(rig[part].m_axis), 1.0f, 1.0e-3f);
            const Aabb bounds = boundsOf(shape[part].m_solid);
            const Vec3 nearest{
                std::clamp(rig[part].m_pivot.x, bounds.min.x, bounds.max.x),
                std::clamp(rig[part].m_pivot.y, bounds.min.y, bounds.max.y),
                std::clamp(rig[part].m_pivot.z, bounds.min.z, bounds.max.z)};
            EXPECT_LT(length(nearest - rig[part].m_pivot), 0.12f);
        }
    }
}

TEST_P(BoatRigTest, HasItsCrewInsideOfItsHull) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    for (const Vec3& hips : {rig.m_driver, rig.m_passenger}) {
        EXPECT_LT(std::abs(hips.x), frame.m_halfWidth);
        EXPECT_GT(hips.z, frame.m_tail);
        EXPECT_LT(hips.z, frame.m_nose);
        EXPECT_GT(hips.y, frame.m_bottom + 0.05f);
    }
}

INSTANTIATE_TEST_SUITE_P(EveryBoat, BoatRigTest, testing::ValuesIn(everyBoat()), TestSupport::nameOf);

/// What is particular to boats with sails.
class SailRigTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(SailRigTest, HoldsItsBoomWithRopesFromTheHull) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 0);
    const Aabb sheet = boundsOf(shape[Part::MAINSHEET].m_solid);
    EXPECT_NEAR(sheet.min.y, rig[Part::MAINSHEET].m_pivot.y, 0.10f);
    EXPECT_NEAR(sheet.max.y, rig.m_sheetHead.y, 0.10f);
    const Aabb boom = boundsOf(shape[Part::BOOM].m_solid);
    EXPECT_GT(rig.m_sheetHead.z, boom.min.z - 0.02f);
    EXPECT_LT(rig.m_sheetHead.z, boom.max.z);
    EXPECT_GT(rig.m_sheetHead.y, boom.min.y);
    EXPECT_LT(rig.m_sheetHead.y, boom.max.y);
}

INSTANTIATE_TEST_SUITE_P(
    EverySailedBoat,
    SailRigTest,
    testing::ValuesIn(TestSupport::stylesBetween(BodyStyle::SAILING_DINGHY, BodyStyle::LIGHT_HELICOPTER)),
    TestSupport::nameOf);

}  // namespace
}  // namespace MakersDozen::Vehicles
