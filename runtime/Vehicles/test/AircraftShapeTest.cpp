#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "AircraftPlan.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Quat.h"
#include "LoosePieces.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"
#include "ShapeBounds.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Aabb;
using Junk::Core::Quat;
using Junk::Core::Vec3;
using TestSupport::boundsOf;
using TestSupport::everyAircraft;
using TestSupport::LoosePieces;
using TestSupport::loosePiecesOf;
using TestSupport::piecesInsideOut;
using TestSupport::SampleRecipe;

/// How far apart what touches may be at each level of detail. The last level has no rods and is left out.
constexpr std::array<float, LEVEL_COUNT - 1> ROOM{0.012f, 0.028f, 0.120f, 0.200f};

constexpr std::array GEAR{Part::GEAR_FRONT, Part::GEAR_LEFT, Part::GEAR_RIGHT};
constexpr std::array TURNING_BLADES{Part::PROPELLER, Part::PROPELLER_RIGHT, Part::ROTOR_BLADES, Part::TAIL_ROTOR};

/// How far blades reach along their axis at one distance from it.
struct Swept {
    float m_first = std::numeric_limits<float>::max();
    float m_last = std::numeric_limits<float>::lowest();
};
constexpr std::size_t RINGS = 12;

/// `recipe` with the choice `index` of each kind of part, starting over where there are fewer.
VehicleRecipe withChoice(VehicleRecipe recipe, std::uint32_t index) {
    const auto choose = [&]<typename Choice>(Choice& choice) {
        choice = static_cast<Choice>(index % static_cast<std::uint32_t>(Choice::COUNT));
    };
    choose(recipe.m_blades);
    choose(recipe.m_tailRotor);
    choose(recipe.m_wingTips);
    choose(recipe.m_propellerEngine);
    choose(recipe.m_stores);
    choose(recipe.m_crew);
    return recipe;
}

Aabb wholeOf(const VehicleShape& shape) {
    Aabb bounds;
    for (const ShapePart& part : shape.m_parts) {
        bounds = merge(bounds, boundsOf(part.m_solid));
    }
    return bounds;
}

using Triangle = std::array<Vec3, 3>;

/// The surfaces of an aircraft that hide what is behind them.
std::vector<Triangle> coversOf(const VehicleShape& shape) {
    std::vector<Triangle> covers;
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        if (std::ranges::find(GEAR, static_cast<Part>(part)) != GEAR.end()) {
            continue;
        }
        for (const ShapeMesh* const mesh : {&shape.m_parts[part].m_solid, &shape.m_parts[part].m_glass}) {
            for (std::size_t first = 0; first < mesh->m_indices.size(); first += 3) {
                Triangle corners;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    corners[corner] = mesh->m_vertices[mesh->m_indices[first + corner]].m_position;
                }
                covers.push_back(corners);
            }
        }
    }
    return covers;
}

/// How far the nearest of `covers` is from `start` along `way`, which is one of the axes.
float awayAlong(std::span<const Triangle> covers, const Vec3& start, const Vec3& way) {
    const Vec3 aside{way.y, way.z, way.x};
    const Vec3 across = cross(way, aside);
    float nearest = std::numeric_limits<float>::max();
    for (const Triangle& corners : covers) {
        std::array<Vec3, 3> from{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            const Vec3 to = corners[corner] - start;
            from[corner] = {dot(to, aside), dot(to, across), dot(to, way)};
        }
        const float whole = cross(from[1] - from[0], from[2] - from[0]).z;
        float away = 0.0f;
        bool isMet = whole != 0.0f;
        for (std::size_t corner = 0; isMet && corner < 3; ++corner) {
            const float share = cross(from[(corner + 1) % 3], from[(corner + 2) % 3]).z / whole;
            isMet = share >= 0.0f;
            away += share * from[corner].z;
        }
        if (isMet && away > 0.0f) {
            nearest = std::min(nearest, away);
        }
    }
    return nearest;
}

/// How far `point` stands out of `covers`: 0 for one with a surface on all sides of it.
float standingOut(std::span<const Triangle> covers, const Vec3& point) {
    constexpr float FAR = 8.0f;
    float least = std::numeric_limits<float>::max();
    for (const Vec3& way : {Vec3{1.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}}) {
        const float before = awayAlong(covers, point, way * -1.0f);
        const float beyond = awayAlong(covers, point, way);
        if (std::max(before, beyond) > FAR) {
            least = std::min(least, std::min(before, beyond));
        }
    }
    return least < std::numeric_limits<float>::max() ? least : 0.0f;
}

class AircraftShapeTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(AircraftShapeTest, FillsItsFrameAtEveryLevel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const AircraftMeasures& measures = frame.m_aircraft;
    const float reach = std::max({measures.m_halfSpan, measures.m_rotorRadius, frame.m_halfWidth});
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const Aabb bounds = wholeOf(shapeOf(GetParam().m_recipe, level));
        EXPECT_NEAR(bounds.max.x, reach, 0.45f);
        EXPECT_NEAR(bounds.min.x, -reach, 0.45f);
        EXPECT_GT(bounds.max.z, frame.m_nose - 0.10f);
        EXPECT_LT(bounds.min.z, frame.m_tail + 0.10f);
        EXPECT_GT(bounds.max.y, measures.m_finTop.y - 0.10f);
    }
}

TEST_P(AircraftShapeTest, StandsOnTheGround) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    if (isSeaplane(frame.m_style)) {
        GTEST_SKIP() << "It floats.";
    }
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        float lowest = wholeOf(shape).min.y;
        if (frame.m_axleCount > 0 && level < FIRST_LEVEL_WITHOUT_WHEELS) {
            EXPECT_GT(lowest, 0.05f) << level;
            lowest = frame.m_axles[0].m_wheelRadius + boundsOf(shape.wheelAt(0)).min.y;
        }
        EXPECT_NEAR(lowest, 0.0f, 0.03f) << level;
    }
}

TEST_P(AircraftShapeTest, HasNothingThatHangsLoose) {
    constexpr std::uint32_t CHOICES = 4;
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

TEST_P(AircraftShapeTest, HasNoPieceInsideOut) {
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        for (const Vec3& at : piecesInsideOut(shapeOf(GetParam().m_recipe, level))) {
            ADD_FAILURE() << level << ": " << at.x << ' ' << at.y << ' ' << at.z;
        }
    }
}

TEST_P(AircraftShapeTest, HidesItsGearInFlight) {
    constexpr std::size_t EVERY = 5;
    constexpr float MOST = 0.06f;
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 1);
    const std::vector<Triangle> covers = coversOf(shape);
    for (const Part part : {Part::GEAR_FRONT, Part::GEAR_LEFT}) {
        const RigPart& leg = rig[part];
        if (!leg.m_isThere) {
            continue;
        }
        SCOPED_TRACE(static_cast<int>(part));
        const std::size_t axle = part == Part::GEAR_FRONT ? 0 : 1;
        const Quat fold = Quat::fromAxisAngle(leg.m_axis, leg.m_widest);
        const auto share = [&](const ShapeMesh& mesh, const Vec3& middle) {
            std::size_t outside = 0;
            std::size_t count = 0;
            for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); vertex += EVERY, ++count) {
                const Vec3 at = middle + mesh.m_vertices[vertex].m_position - leg.m_pivot;
                outside += standingOut(covers, leg.m_pivot + rotate(fold, at)) > MOST ? 1U : 0U;
            }
            return static_cast<float>(outside) / static_cast<float>(count);
        };
        EXPECT_LT(share(shape[part].m_solid, {}), 0.10f);
        EXPECT_LT(share(shape.wheelAt(axle), frame.wheelMiddle(axle, true)), 0.03f);
    }
}

TEST_P(AircraftShapeTest, TurnsItsBladesClearOfEverythingElse) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 1);
    for (const Part part : TURNING_BLADES) {
        const RigPart& own = rig[part];
        if (!own.m_isThere) {
            continue;
        }
        SCOPED_TRACE(static_cast<int>(part));
        const Vec3 axis = own.m_axis;
        const auto alongOf = [&](const Vec3& at) { return dot(at - own.m_pivot, axis); };
        const auto awayOf = [&](const Vec3& at) { return length(at - own.m_pivot - axis * alongOf(at)); };
        float radius = 0.0f;
        for (const ShapeVertex& vertex : shape[part].m_solid.m_vertices) {
            radius = std::max(radius, awayOf(vertex.m_position));
        }
        std::array<Swept, RINGS> rings{};
        for (const ShapeVertex& vertex : shape[part].m_solid.m_vertices) {
            const auto ring = static_cast<std::size_t>(awayOf(vertex.m_position) / radius * (RINGS - 0.01f));
            for (std::size_t near = ring > 0 ? ring - 1 : 0; near < std::min(ring + 2, RINGS); ++near) {
                rings[near].m_first = std::min(rings[near].m_first, alongOf(vertex.m_position));
                rings[near].m_last = std::max(rings[near].m_last, alongOf(vertex.m_position));
            }
        }
        for (std::size_t other = 0; other < PART_COUNT; ++other) {
            const auto its = static_cast<Part>(other);
            if (its == part || its == Part::ROTOR) {
                continue;
            }
            for (const ShapeVertex& vertex : shape.m_parts[other].m_solid.m_vertices) {
                const Vec3& at = vertex.m_position;
                const float along = alongOf(at);
                const float away = awayOf(at) / radius;
                if (away > 0.35f && away < 1.0f) {
                    const Swept& ring = rings[static_cast<std::size_t>(away * RINGS)];
                    EXPECT_FALSE(along > ring.m_first && along < ring.m_last)
                        << other << ": " << at.x << ' ' << at.y << ' ' << at.z;
                }
            }
        }
    }
}

TEST(AircraftShapeTest, KeepsTheWindowsOfItsPassengersAtEveryLevel) {
    const auto litOn = [](BodyStyle style, std::size_t level) {
        return std::ranges::count_if(
            shapeOf({.m_body = style}, level)[Part::BODY].m_solid.m_vertices, [](const auto& at) {
                return at.m_finish == Finish::DARK_GLASS && at.m_pattern == static_cast<std::uint32_t>(Pane::LIT);
            });
    };
    constexpr std::ptrdiff_t CORNERS = 4;
    for (const BodyStyle style : {BodyStyle::AIRLINER, BodyStyle::REGIONAL_AIRLINER}) {
        const std::ptrdiff_t usual = litOn(style, 2);
        ASSERT_GE(usual, 40 * CORNERS);
        EXPECT_EQ(litOn(style, 3), usual);
        EXPECT_EQ(litOn(style, 4), usual);
    }
}

INSTANTIATE_TEST_SUITE_P(EveryAircraft, AircraftShapeTest, testing::ValuesIn(everyAircraft()), TestSupport::nameOf);

/// What a real aircraft measures. A regional airliner comes between two of them.
struct Likeness {
    BodyStyle m_style = BodyStyle::AIRLINER;
    float m_length = 0.0f;
    /// From tip to tip of its wings or its rotor.
    float m_span = 0.0f;
    float m_height = 0.0f;
};

class AircraftLikenessTest : public testing::TestWithParam<Likeness> {};

TEST_P(AircraftLikenessTest, HasTheSizeOfARealOne) {
    constexpr float SHARE = 0.06f;
    const Likeness& real = GetParam();
    const VehicleFrame frame = frameOf({.m_body = real.m_style});
    VehicleShape shape = shapeOf({.m_body = real.m_style}, 0);
    const float tail = boundsOf(shape[Part::TAIL_ROTOR].m_solid).max.y;
    for (const Part blades : {Part::ROTOR_BLADES, Part::TAIL_ROTOR}) {
        shape.m_parts[static_cast<std::size_t>(blades)] = {};
    }
    const Aabb bounds = wholeOf(shape);
    const float height = std::max(bounds.max.y, tail) - std::min(bounds.min.y, 0.0f);
    const float half = std::max(frame.m_aircraft.m_halfSpan, frame.m_aircraft.m_rotorRadius);

    EXPECT_NEAR(bounds.max.z - bounds.min.z, real.m_length, SHARE * real.m_length);
    EXPECT_NEAR(2.0f * half, real.m_span, SHARE * real.m_span);
    EXPECT_NEAR(height, real.m_height, 2.0f * SHARE * real.m_height);
}

INSTANTIATE_TEST_SUITE_P(
    EveryAircraft,
    AircraftLikenessTest,
    testing::Values(
        Likeness{BodyStyle::LIGHT_HELICOPTER, 10.93f, 10.69f, 3.14f},
        Likeness{BodyStyle::TRANSPORT_HELICOPTER, 15.40f, 16.36f, 5.13f},
        Likeness{BodyStyle::AIRLINER, 37.57f, 35.80f, 11.76f},
        Likeness{BodyStyle::REGIONAL_AIRLINER, 30.00f, 27.74f, 8.00f},
        Likeness{BodyStyle::FIGHTER, 15.03f, 9.45f, 5.09f},
        Likeness{BodyStyle::TWIN_FIGHTER, 17.07f, 12.31f, 4.66f},
        Likeness{BodyStyle::FLOATPLANE, 10.10f, 14.63f, 4.19f},
        Likeness{BodyStyle::FLYING_BOAT, 19.82f, 28.60f, 9.00f}));

}  // namespace
}  // namespace MakersDozen::Vehicles
