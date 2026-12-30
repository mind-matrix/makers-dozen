#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Aabb;
using Junk::Core::Quat;
using Junk::Core::Vec3;
using TestSupport::everyCar;
using TestSupport::everyCycle;
using TestSupport::everyStyle;
using TestSupport::SampleRecipe;
using TestSupport::usual;

/// How far mirrors, bumpers and what stands on the roof reach beyond the measures of the body.
constexpr float FITTINGS = 0.40f;

void expectWellFormed(const ShapeMesh& mesh, const char* what) {
    ASSERT_EQ(mesh.m_indices.size() % 3, 0u) << what;
    std::size_t wrongWay = 0;
    for (const ShapeVertex& vertex : mesh.m_vertices) {
        ASSERT_TRUE(
            std::isfinite(vertex.m_position.x) && std::isfinite(vertex.m_position.y) &&
            std::isfinite(vertex.m_position.z))
            << what;
        ASSERT_NEAR(length(vertex.m_normal), 1.0f, 1.0e-3f) << what;
        ASSERT_LT(vertex.m_finish, Finish::COUNT) << what;
        ASSERT_GE(vertex.m_shade, 0.0f) << what;
        ASSERT_LE(vertex.m_shade, 1.0f) << what;
    }
    for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
        std::array<const ShapeVertex*, 3> corners{};
        for (std::size_t corner = 0; corner < 3; ++corner) {
            ASSERT_LT(mesh.m_indices[first + corner], mesh.m_vertices.size()) << what;
            corners[corner] = &mesh.m_vertices[mesh.m_indices[first + corner]];
        }
        const Vec3 facing =
            cross(corners[1]->m_position - corners[0]->m_position, corners[2]->m_position - corners[0]->m_position);
        wrongWay += dot(facing, corners[0]->m_normal + corners[1]->m_normal + corners[2]->m_normal) < 0.0f ? 1U : 0U;
    }
    EXPECT_LE(wrongWay * 1000, mesh.triangleCount()) << what << ": " << wrongWay;
}

Aabb boundsOf(const ShapeMesh& mesh) {
    Aabb bounds;
    for (const ShapeVertex& vertex : mesh.m_vertices) {
        bounds = merge(bounds, vertex.m_position);
    }
    return bounds;
}

Aabb boundsOf(const VehicleShape& shape) {
    Aabb bounds;
    for (const ShapePart& part : shape.m_parts) {
        bounds = merge(merge(bounds, boundsOf(part.m_solid)), boundsOf(part.m_glass));
    }
    return bounds;
}

/// How far the painted triangle of `corners` reaches along `end`, 1 for the nose and -1 for the tail, at `point`, or
/// nothing where it is not in front of or behind `point` or hardly faces that way.
std::optional<float> reachAt(const std::array<Vec3, 3>& corners, const Vec3& point, float end) {
    const Vec3 across = cross(corners[1] - corners[0], corners[2] - corners[0]);
    if (across.z * end <= 0.7f * length(across)) {
        return std::nullopt;
    }
    std::array<float, 3> shares{};
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const Vec3 from = corners[(corner + 1) % 3] - point;
        const Vec3 to = corners[(corner + 2) % 3] - point;
        shares[corner] = (from.x * to.y - from.y * to.x) / across.z;
        if (shares[corner] < 0.0f) {
            return std::nullopt;
        }
    }
    return end * (corners[0].z * shares[0] + corners[1].z * shares[1] + corners[2].z * shares[2]);
}

std::array<Vec3, 3> triangleOf(const ShapeMesh& mesh, std::size_t first) {
    std::array<Vec3, 3> corners{};
    for (std::size_t corner = 0; corner < 3; ++corner) {
        corners[corner] = mesh.m_vertices[mesh.m_indices[first + corner]].m_position;
    }
    return corners;
}

/// The share of the triangles of `finish` whose middles are behind the paint of `end`.
float shareBehindPaint(const VehicleShape& shape, Finish finish, float end) {
    std::vector<std::array<Vec3, 3>> paint;
    std::vector<Vec3> middles;
    for (const ShapePart& part : shape.m_parts) {
        const ShapeMesh& mesh = part.m_solid;
        for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
            const std::array<Vec3, 3> corners = triangleOf(mesh, first);
            const Vec3 middle = (corners[0] + corners[1] + corners[2]) / 3.0f;
            const Finish its = mesh.m_vertices[mesh.m_indices[first]].m_finish;
            if (its == Finish::PAINT && middle.z * end > 0.0f) {
                paint.push_back(corners);
            } else if (its == finish) {
                middles.push_back(middle);
            }
        }
    }
    const auto isBehind = [&](const Vec3& middle) {
        return std::ranges::any_of(paint, [&](const std::array<Vec3, 3>& corners) {
            return reachAt(corners, middle, end).value_or(-1.0e6f) > middle.z * end + 0.001f;
        });
    };
    const auto behind = static_cast<float>(std::ranges::count_if(middles, isBehind));
    return behind / static_cast<float>(std::max<std::size_t>(middles.size(), 1));
}

/// How far `point` is from the triangle of `corners`.
float distanceTo(const std::array<Vec3, 3>& corners, const Vec3& point) {
    const Vec3 across = cross(corners[1] - corners[0], corners[2] - corners[0]);
    const float size = length(across);
    bool isBeside = size < 1.0e-9f;
    float nearest = std::numeric_limits<float>::max();
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const Vec3 side = corners[(corner + 1) % 3] - corners[corner];
        const Vec3 from = point - corners[corner];
        const float along = std::clamp(dot(from, side) / std::max(dot(side, side), 1.0e-12f), 0.0f, 1.0f);
        nearest = std::min(nearest, length(from - side * along));
        isBeside = isBeside || dot(cross(side, from), across) < 0.0f;
    }
    return isBeside ? nearest : std::abs(dot(point - corners[0], across)) / size;
}

/// How far the outside of `coarse` is from that of `fine` at the worst 5 % of it.
float worstDistance(const VehicleShape& fine, const VehicleShape& coarse) {
    constexpr std::size_t EVERY = 11;
    std::vector<std::array<Vec3, 3>> triangles;
    for (const ShapePart& part : coarse.m_parts) {
        for (const ShapeMesh* const mesh : {&part.m_solid, &part.m_glass}) {
            for (std::size_t first = 0; first < mesh->m_indices.size(); first += 3) {
                triangles.push_back(triangleOf(*mesh, first));
            }
        }
    }
    std::vector<float> distances;
    for (const ShapePart& part : fine.m_parts) {
        for (std::size_t vertex = 0; vertex < part.m_solid.m_vertices.size(); vertex += EVERY) {
            if (part.m_solid.m_vertices[vertex].m_finish == Finish::PAINT) {
                const Vec3& point = part.m_solid.m_vertices[vertex].m_position;
                float nearest = std::numeric_limits<float>::max();
                for (const std::array<Vec3, 3>& corners : triangles) {
                    nearest = std::min(nearest, distanceTo(corners, point));
                }
                distances.push_back(nearest);
            }
        }
    }
    std::ranges::sort(distances);
    return distances[distances.size() * 95 / 100];
}

/// How far the triangle of `corners` is from `point` along `axis`, 0 for x, 1 for y and 2 for z, or nothing where it is
/// not in line with it.
std::optional<float> awayAlong(const std::array<Vec3, 3>& corners, const Vec3& point, std::size_t axis) {
    const auto turned = [axis](const Vec3& at) {
        return axis == 0 ? Vec3{at.y, at.z, at.x} : axis == 1 ? Vec3{at.z, at.x, at.y} : at;
    };
    const std::array<Vec3, 3> from{turned(corners[0] - point), turned(corners[1] - point), turned(corners[2] - point)};
    const float across = cross(from[1] - from[0], from[2] - from[0]).z;
    float away = 0.0f;
    for (std::size_t corner = 0; corner < 3; ++corner) {
        const float share = cross(from[(corner + 1) % 3], from[(corner + 2) % 3]).z / across;
        if (!(share >= 0.0f)) {
            return std::nullopt;
        }
        away += share * from[corner].z;
    }
    return away;
}

/// The vertices that `isLookedAt` picks that have no bodywork on their way out along `axis`, up or away from the
/// middle, when they are moved by `offset`. A way out through a gap between two panels does not count.
template <typename IsLookedAt>
std::size_t uncoveredBy(const VehicleShape& shape, IsLookedAt isLookedAt, std::size_t axis, const Vec3& offset) {
    constexpr float GAP = 0.015f;
    constexpr std::array BESIDE{
        Vec3{}, Vec3{GAP, GAP, GAP}, Vec3{-GAP, -GAP, -GAP}, Vec3{GAP, GAP, -GAP}, Vec3{-GAP, -GAP, GAP}};
    std::vector<std::array<Vec3, 3>> bodywork;
    std::vector<Vec3> points;
    for (const ShapePart& part : shape.m_parts) {
        for (const ShapeMesh* const mesh : {&part.m_solid, &part.m_glass}) {
            for (std::size_t first = 0; first < mesh->m_indices.size(); first += 3) {
                bool isBodywork = mesh->m_vertices[mesh->m_indices[first]].m_finish != Finish::CABIN;
                for (std::size_t corner = 0; corner < 3; ++corner) {
                    const ShapeVertex& vertex = mesh->m_vertices[mesh->m_indices[first + corner]];
                    if (isLookedAt(vertex)) {
                        points.push_back(vertex.m_position);
                        isBodywork = false;
                    }
                }
                if (isBodywork) {
                    bodywork.push_back(triangleOf(*mesh, first));
                }
            }
        }
    }
    const auto byPlace = [](const Vec3& a, const Vec3& b) { return std::tie(a.x, a.y, a.z) < std::tie(b.x, b.y, b.z); };
    std::ranges::sort(points, byPlace);
    points.erase(
        std::ranges::unique(points, [](const Vec3& a, const Vec3& b) { return length(a - b) < 1.0e-4f; }).begin(),
        points.end());
    EXPECT_FALSE(points.empty());
    return static_cast<std::size_t>(std::ranges::count_if(points, [&](const Vec3& point) {
        const Vec3 from = point + offset;
        const float out = axis == 0 && from.x < 0.0f ? -1.0f : 1.0f;
        const auto isOpenAt = [&](const Vec3& start) {
            return std::ranges::none_of(bodywork, [&](const std::array<Vec3, 3>& corners) {
                return awayAlong(corners, start, axis).value_or(-1.0f) * out > 0.0f;
            });
        };
        return std::ranges::all_of(BESIDE, [&](const Vec3& beside) { return isOpenAt(from + beside); });
    }));
}

bool isSeat(const ShapeVertex& vertex) {
    return vertex.m_finish == Finish::SEAT;
}

/// The points of the panes of `mesh` along one of their upright sides, the first or the last, from their feet upwards.
std::vector<Vec3> uprightOf(const ShapeMesh& mesh, bool isFirst) {
    const auto acrossOf = [](const ShapeVertex& vertex) { return vertex.m_place.x; };
    const auto [least, most] = std::ranges::minmax(mesh.m_vertices, {}, acrossOf);
    const float side = acrossOf(isFirst ? least : most);
    std::vector<Vec3> points;
    for (const ShapeVertex& vertex : mesh.m_vertices) {
        if (std::abs(acrossOf(vertex) - side) < 1.0e-4f) {
            points.push_back(vertex.m_position);
        }
    }
    std::ranges::sort(points, {}, &Vec3::y);
    return points;
}

/// How far `points` are at most from the straight line between the first and the last one, seen from the side.
float bendOf(const std::vector<Vec3>& points) {
    const Vec3 way = points.back() - points.front();
    float most = 0.0f;
    for (const Vec3& point : points) {
        const Vec3 from = point - points.front();
        most = std::max(most, std::abs(from.y * way.z - from.z * way.y) / std::hypot(way.y, way.z));
    }
    return most;
}

/// The places of the sharp lines that are pressed into the painted metal of `mesh` which faces `facing`: where two of
/// its vertices are at the same place and more than `degrees` apart.
std::vector<Vec3> foldsOf(const ShapeMesh& mesh, const Vec3& facing, float degrees) {
    const float sharp = std::cos(degrees * std::numbers::pi_v<float> / 180.0f);
    std::vector<ShapeVertex> metal;
    std::ranges::copy_if(mesh.m_vertices, std::back_inserter(metal), [&](const ShapeVertex& vertex) {
        return vertex.m_finish == Finish::PAINT && dot(vertex.m_normal, facing) > 0.6f;
    });
    const auto placeOf = [](const ShapeVertex& vertex) {
        return std::tie(vertex.m_position.x, vertex.m_position.y, vertex.m_position.z);
    };
    std::ranges::sort(metal, [&](const ShapeVertex& a, const ShapeVertex& b) { return placeOf(a) < placeOf(b); });
    std::vector<Vec3> folds;
    for (std::size_t index = 1; index < metal.size(); ++index) {
        const ShapeVertex& before = metal[index - 1];
        const ShapeVertex& vertex = metal[index];
        if (placeOf(before) == placeOf(vertex) && dot(before.m_normal, vertex.m_normal) < sharp) {
            folds.push_back(vertex.m_position);
        }
    }
    return folds;
}

/// How far the painted metal of `mesh` reaches ahead between two heights, beside the middle of the nose.
float aheadBetween(const ShapeMesh& mesh, float low, float high) {
    constexpr float WIDE = 0.45f;
    float most = std::numeric_limits<float>::lowest();
    for (const ShapeVertex& vertex : mesh.m_vertices) {
        const Vec3& place = vertex.m_position;
        if (vertex.m_finish == Finish::PAINT && std::abs(place.x) < WIDE && place.y > low && place.y < high) {
            most = std::max(most, place.z);
        }
    }
    return most;
}

class VehicleShapeTest : public testing::TestWithParam<SampleRecipe> {};

/// What is particular to vehicles with a cabin.
class CarShapeTest : public testing::TestWithParam<SampleRecipe> {};

class CycleShapeTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(VehicleShapeTest, IsWellFormedAtEveryLevel) {
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        for (const ShapePart& part : shape.m_parts) {
            expectWellFormed(part.m_solid, "solid");
            expectWellFormed(part.m_glass, "glass");
        }
        expectWellFormed(shape.m_wheel, "wheel");
        expectWellFormed(shape.m_hub, "hub");
    }
}

TEST_P(CarShapeTest, FillsItsFrameAtEveryLevel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        const Aabb bounds = boundsOf(shapeOf(GetParam().m_recipe, level));
        EXPECT_NEAR(bounds.max.x, -bounds.min.x, 0.02f);
        EXPECT_GT(bounds.max.x, frame.m_halfWidth - 0.05f);
        EXPECT_LT(bounds.max.x, frame.m_halfWidth + FITTINGS);
        EXPECT_NEAR(bounds.max.z, frame.m_nose, 0.12f);
        EXPECT_NEAR(bounds.min.z, frame.m_tail, 0.25f);
        EXPECT_GE(bounds.min.y, -1.0e-3f);
        EXPECT_GT(bounds.max.y, frame.m_roofHeight - 0.06f);
    }
}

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

TEST_P(CarShapeTest, ShowsItsLampsAndItsGrilleAtEveryLevel) {
    constexpr float NOSE = 1.0f;
    constexpr float TAIL = -1.0f;
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        for (const auto& [finish, end] :
             {std::pair{Finish::HEAD_LAMP, NOSE}, {Finish::GRILLE, NOSE}, {Finish::TAIL_LAMP, TAIL}}) {
            EXPECT_LT(shareBehindPaint(shape, finish, end), 0.05f) << level << ", " << static_cast<int>(finish);
        }
    }
}

TEST_P(CarShapeTest, KeepsItsSeatsInsideItsCabin) {
    constexpr std::size_t ACROSS = 0;
    constexpr std::size_t UP = 1;
    constexpr float ROOM = 0.02f;
    for (std::size_t level = 0; level < 2; ++level) {
        SCOPED_TRACE(level);
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        EXPECT_EQ(uncoveredBy(shape, isSeat, UP, {0.0f, ROOM, -ROOM}), 0u);
        EXPECT_EQ(uncoveredBy(shape, isSeat, ACROSS, {}), 0u);
    }
}

TEST(VehicleSeatTest, AreBeneathALowAndNarrowRoof) {
    constexpr std::size_t UP = 1;
    VehicleRecipe recipe = usual(BodyStyle::COUPE);
    recipe.m_width = -1.0f;
    recipe.m_height = -1.0f;
    recipe.m_cabinTaper = 1.0f;

    EXPECT_EQ(uncoveredBy(shapeOf(recipe, 0), isSeat, UP, {0.0f, 0.02f, -0.02f}), 0u);
}

TEST_P(CarShapeTest, HidesItsUndersideAndItsFloorsBehindItsWalls) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const auto isFloor = [&frame](const ShapeVertex& vertex) {
        const auto isBeside = [&](const Axle& axle) {
            return std::abs(vertex.m_position.z - axle.m_along) < frame.m_archRadius + 0.03f;
        };
        return (vertex.m_finish == Finish::UNDERBODY || vertex.m_finish == Finish::CABIN) &&
               std::abs(vertex.m_normal.y) > 0.9f && vertex.m_position.y < frame.m_sill + 0.3f &&
               !isBeside(frame.frontAxle()) && !isBeside(frame.lastAxle());
    };
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        EXPECT_EQ(uncoveredBy(shapeOf(GetParam().m_recipe, level), isFloor, 0, {}), 0u) << level;
    }
}

TEST_P(CarShapeTest, HidesTheInsideOfItsWheelArchesBehindItsWalls) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const auto isLiner = [&frame](const ShapeVertex& vertex) {
        const Vec3& place = vertex.m_position;
        const float ahead = place.z - frame.frontAxle().m_along;
        const float behind = frame.m_rear == RearKind::BOX ? 0.0f : frame.lastAxle().m_along - place.z;
        const float radius = frame.m_archRadius;
        const bool isAtEnd =
            (ahead > 0.8f * radius && ahead < 1.1f * radius) || (behind > 0.8f * radius && behind < 1.1f * radius);
        return vertex.m_finish == Finish::UNDERBODY && std::abs(vertex.m_normal.x) < 0.1f &&
               std::abs(vertex.m_normal.y) < 0.9f && isAtEnd;
    };
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        EXPECT_EQ(uncoveredBy(shapeOf(GetParam().m_recipe, level), isLiner, 0, {}), 0u) << level;
    }
}

TEST_P(CarShapeTest, HasItsHeadLampsInFrontOfItsPaint) {
    constexpr float NEAR = 0.05f;
    constexpr std::size_t STEPS = 6;
    for (std::size_t lamps = 0; lamps < static_cast<std::size_t>(HeadLamps::COUNT); ++lamps) {
        VehicleRecipe recipe = GetParam().m_recipe;
        recipe.m_headLamps = static_cast<HeadLamps>(lamps);
        for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
            const ShapeMesh body = shapeOf(recipe, level)[Part::BODY].m_solid;
            std::vector<Vec3> points;
            Aabb bounds;
            for (std::size_t first = 0; first < body.m_indices.size(); first += 3) {
                if (body.m_vertices[body.m_indices[first]].m_finish != Finish::HEAD_LAMP) {
                    continue;
                }
                const std::array<Vec3, 3> corners = triangleOf(body, first);
                for (std::size_t step = 0; step < (STEPS + 1) * (STEPS + 1); ++step) {
                    const float along = static_cast<float>(step % (STEPS + 1)) / STEPS;
                    const float up = static_cast<float>(step / (STEPS + 1)) / STEPS;
                    if (corners[0].x > 0.0f && along + up <= 1.0f) {
                        points.push_back(
                            corners[0] + (corners[1] - corners[0]) * along + (corners[2] - corners[0]) * up);
                        bounds = merge(bounds, points.back());
                    }
                }
            }
            std::vector<std::array<Vec3, 3>> paint;
            for (std::size_t first = 0; first < body.m_indices.size(); first += 3) {
                const std::array<Vec3, 3> corners = triangleOf(body, first);
                Aabb around;
                for (const Vec3& corner : corners) {
                    around = merge(around, corner);
                }
                if (body.m_vertices[body.m_indices[first]].m_finish == Finish::PAINT && around.max.x > bounds.min.x &&
                    around.min.x < bounds.max.x && around.max.y > bounds.min.y && around.min.y < bounds.max.y &&
                    around.max.z > bounds.min.z) {
                    paint.push_back(corners);
                }
            }
            const auto isBehindPaint = [&](const Vec3& point) {
                return std::ranges::any_of(paint, [&](const auto& corners) {
                    const float away = awayAlong(corners, point, 2).value_or(-1.0f);
                    return away > 0.0f && away < NEAR;
                });
            };

            EXPECT_FALSE(points.empty());
            EXPECT_EQ(std::ranges::count_if(points, isBehindPaint), 0) << lamps << ", " << level;
        }
    }
}

TEST_P(CarShapeTest, HasNoCracksBetweenItsWingsAndItsShoulders) {
    constexpr float NEAR = 0.01f;
    constexpr float GAP = 0.01f;
    constexpr float HAIR = 0.01f;
    using Edge = std::array<float, 6>;
    const auto edgeOf = [](const Vec3& from, const Vec3& to) {
        const Edge one{from.x, from.y, from.z, to.x, to.y, to.z};
        const Edge other{to.x, to.y, to.z, from.x, from.y, from.z};
        return std::min(one, other);
    };
    const float cowl = frameOf(GetParam().m_recipe).m_cowl;
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        const ShapeMesh& mesh = shape[Part::BODY].m_solid;
        std::vector<std::array<Vec3, 3>> body;
        for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
            const std::array<Vec3, 3> corners = triangleOf(mesh, first);
            const ShapeVertex& vertex = mesh.m_vertices[mesh.m_indices[first]];
            if (vertex.m_finish == Finish::PAINT && corners[0].x > 0.0f && corners[0].z > cowl) {
                body.push_back(corners);
            }
        }
        const auto isUnder = [](const std::vector<std::array<Vec3, 3>>& tops, const Vec3& point) {
            return std::ranges::any_of(tops, [&](const std::array<Vec3, 3>& corners) {
                return std::abs(awayAlong(corners, point, 1).value_or(1.0f)) < NEAR;
            });
        };
        const float line = boundsOf(shape[Part::BONNET].m_solid).min.y;
        std::map<Edge, std::size_t> uses;
        for (const std::array<Vec3, 3>& corners : body) {
            for (std::size_t corner = 0; corner < 3; ++corner) {
                ++uses[edgeOf(corners[corner], corners[(corner + 1) % 3])];
            }
        }
        std::size_t cracks = 0;
        std::size_t joints = 0;
        for (const auto& [edge, count] : uses) {
            const Vec3 from{edge[0], edge[1], edge[2]};
            const Vec3 to{edge[3], edge[4], edge[5]};
            const Vec3 middle = (from + to) * 0.5f;
            const bool isFlat = std::abs(to.y - from.y) < length(to - from) / 2.0f;
            if (count > 1 || !isFlat || middle.y < line || middle.z < cowl + 0.1f) {
                continue;
            }
            const Vec3 aside = normalize(cross(to - from, Vec3{0.0f, 1.0f, 0.0f})) * GAP;
            if (isUnder(body, middle + aside) && isUnder(body, middle - aside)) {
                ++joints;
                cracks += isUnder(body, middle + aside * HAIR) && isUnder(body, middle - aside * HAIR) ? 0U : 1U;
            }
        }

        EXPECT_GT(joints, 0U) << level;
        EXPECT_EQ(cracks, 0U) << level;
    }
}

TEST_P(CarShapeTest, HasTwoCreasesInEachHalfOfItsBonnetThatMeetTowardsTheNose) {
    constexpr float LEAST_DEGREES = 2.5f;
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        std::vector<Vec3> folds = foldsOf(shape[Part::BONNET].m_solid, {0.0f, 1.0f, 0.0f}, LEAST_DEGREES);
        std::erase_if(folds, [](const Vec3& fold) { return fold.x < 0.0f; });
        ASSERT_GE(folds.size(), 4u) << level;
        const auto [rear, front] = std::ranges::minmax(folds, {}, &Vec3::z);
        const float middle = 0.5f * (rear.z + front.z);
        const auto isAtNose = [&](const Vec3& fold) { return fold.z > middle; };
        const auto atNose = std::ranges::partition(folds, std::not_fn(isAtNose));
        const auto [inside, outside] = std::ranges::minmax(std::span{folds.begin(), atNose.begin()}, {}, &Vec3::x);
        const auto [noseInside, noseOutside] = std::ranges::minmax(atNose, {}, &Vec3::x);

        EXPECT_GT(outside.x - inside.x, 0.15f) << level;
        EXPECT_LT(noseInside.x, inside.x) << level;
        EXPECT_LT(noseOutside.x, outside.x) << level;
    }
}

TEST_P(CarShapeTest, HasFrontWindowsBetweenStraightPillars) {
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 0);
    const ShapeMesh& glass = shape.m_parts[static_cast<std::size_t>(Part::DOOR_FRONT_LEFT)].m_glass;
    const std::vector<Vec3> ahead = uprightOf(glass, true);
    const std::vector<Vec3> behind = uprightOf(glass, false);
    ASSERT_GT(ahead.size(), 2u);
    ASSERT_GT(behind.size(), 2u);

    EXPECT_LT(bendOf(ahead), 0.02f * length(ahead.back() - ahead.front()));
    EXPECT_LT(bendOf(behind), 0.01f * length(behind.back() - behind.front()));
    EXPECT_GT(ahead.back().z - behind.back().z, 0.25f * (ahead.front().z - behind.front().z));
}

TEST_P(CarShapeTest, HasSharpLinesPressedIntoItsDoorsAboveAndBelow) {
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        SCOPED_TRACE(level);
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        const ShapeMesh& door = shape[Part::DOOR_FRONT_LEFT].m_solid;
        const std::vector<Vec3> folds = foldsOf(door, {1.0f, 0.0f, 0.0f}, 15.0f);
        const float foot = boundsOf(door).min.y;
        const float middle = std::lerp(foot, frameOf(GetParam().m_recipe).m_waist.at(0.0f), 0.5f);
        std::vector<Vec3> above;
        std::vector<Vec3> below;
        std::ranges::partition_copy(folds, std::back_inserter(above), std::back_inserter(below), [&](const Vec3& fold) {
            return fold.y > middle;
        });
        for (const std::vector<Vec3>& line : {above, below}) {
            ASSERT_GT(line.size(), 2u);
            const auto [last, first] = std::ranges::minmax(line, {}, &Vec3::z);
            const Aabb bounds = boundsOf(door);
            EXPECT_GT(first.z - last.z, 0.6f * (bounds.max.z - bounds.min.z));
        }
    }
}

TEST_P(VehicleShapeTest, HasThePartsOfItsRigWhereThatSaysAndNoOthers) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    const VehicleShape shape = shapeOf(GetParam().m_recipe, 0);
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        EXPECT_EQ(shape.m_parts[part].m_solid.triangleCount() > 0, rig.m_parts[part].m_isThere) << part;
    }
}

TEST_P(VehicleShapeTest, IsSimplerAtEveryLevel) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    std::size_t before = shapeOf(GetParam().m_recipe, 0).triangleCount(frame);
    EXPECT_LT(before, 110000u);
    for (std::size_t level = 1; level < LEVEL_COUNT; ++level) {
        const std::size_t count = shapeOf(GetParam().m_recipe, level).triangleCount(frame);
        EXPECT_LT(count * 4, before * 3) << level;
        before = count;
    }
    EXPECT_LT(before, Vehicles::isCycle(GetParam().m_recipe.m_body) ? 2000u : 1500u);
}

TEST_P(VehicleShapeTest, IsAsCloseToTheFinestLevelAsItSays) {
    const VehicleShape fine = shapeOf(GetParam().m_recipe, 0);
    for (std::size_t level = 1; level < LEVEL_COUNT; ++level) {
        const float distance = worstDistance(fine, shapeOf(GetParam().m_recipe, level));
        EXPECT_LT(distance, LEVEL_ERRORS[level]) << level;
        EXPECT_TRUE(level > 1 || distance > 0.2f * LEVEL_ERRORS[level]) << distance;
    }
}

TEST_P(VehicleShapeTest, KeepsWhatStandsOutAtItsSecondLevel) {
    const VehicleShape fine = shapeOf(GetParam().m_recipe, 0);
    const VehicleShape coarse = shapeOf(GetParam().m_recipe, 1);
    const auto patternsOf = [](const ShapePart& part, Finish finish) {
        std::set<std::uint32_t> patterns;
        for (const ShapeVertex& vertex : part.m_solid.m_vertices) {
            if (vertex.m_finish == finish) {
                patterns.insert(vertex.m_pattern);
            }
        }
        return patterns;
    };
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        for (const Finish finish : {Finish::PLATE, Finish::INDICATOR, Finish::BRIGHT, Finish::GRILLE}) {
            EXPECT_EQ(patternsOf(coarse.m_parts[part], finish), patternsOf(fine.m_parts[part], finish))
                << part << ", " << static_cast<int>(finish);
        }
    }
    const auto widthOf = [](const VehicleShape& shape) { return boundsOf(shape[Part::MIRROR_LEFT].m_solid).max.x; };
    EXPECT_NEAR(widthOf(coarse), widthOf(fine), LEVEL_ERRORS[1]);
}

TEST_P(VehicleShapeTest, IsOneMeshFromAfar) {
    for (std::size_t level = FIRST_WHOLE_LEVEL; level < LEVEL_COUNT; ++level) {
        const VehicleShape shape = shapeOf(GetParam().m_recipe, level);
        for (std::size_t part = 0; part < PART_COUNT; ++part) {
            const std::size_t triangles =
                shape.m_parts[part].m_solid.triangleCount() + shape.m_parts[part].m_glass.triangleCount();
            EXPECT_EQ(triangles > 0, static_cast<Part>(part) == Part::BODY) << level << ' ' << part;
        }
        EXPECT_EQ(shape.m_wheel.triangleCount() == 0, level >= FIRST_LEVEL_WITHOUT_WHEELS) << level;
    }
}

TEST_P(VehicleShapeTest, HasWheelsOfTheSizeOfItsFrame) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);

    const Aabb wheel = boundsOf(shapeOf(GetParam().m_recipe, 0).m_wheel);

    EXPECT_NEAR(wheel.max.y, frame.frontAxle().m_wheelRadius, 0.01f);
    EXPECT_NEAR(wheel.max.z, frame.frontAxle().m_wheelRadius, 0.01f);
    EXPECT_NEAR(wheel.max.x - wheel.min.x, frame.frontAxle().m_tyreWidth, 0.065f);
}

INSTANTIATE_TEST_SUITE_P(EveryStyle, VehicleShapeTest, testing::ValuesIn(everyStyle()), TestSupport::nameOf);

INSTANTIATE_TEST_SUITE_P(EveryCar, CarShapeTest, testing::ValuesIn(everyCar()), TestSupport::nameOf);

INSTANTIATE_TEST_SUITE_P(EveryCycle, CycleShapeTest, testing::ValuesIn(everyCycle()), TestSupport::nameOf);

/// How many triangles of `finish` the body of `shape` has.
std::size_t trianglesOf(const VehicleShape& shape, Finish finish) {
    const ShapeMesh& body = shape.m_parts[static_cast<std::size_t>(Part::BODY)].m_solid;
    std::size_t count = 0;
    for (std::size_t first = 0; first < body.m_indices.size(); first += 3) {
        count += body.m_vertices[body.m_indices[first]].m_finish == finish ? 1U : 0U;
    }
    return count;
}

TEST(VehicleCladdingTest, IsBlackPlasticAroundTheWheels) {
    VehicleRecipe recipe = usual(BodyStyle::OFF_ROADER);
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        SCOPED_TRACE(level);
        recipe.m_cladding = Cladding::NONE;
        const VehicleShape plain = shapeOf(recipe, level);
        recipe.m_cladding = Cladding::ARCHES;
        const VehicleShape clad = shapeOf(recipe, level);

        EXPECT_GT(trianglesOf(clad, Finish::TRIM), trianglesOf(plain, Finish::TRIM));
        EXPECT_LT(trianglesOf(clad, Finish::PAINT), trianglesOf(plain, Finish::PAINT));
    }
}

/// Where `point` of `part` is when that is wide open.
Vec3 opened(const RigPart& part, const Vec3& point) {
    return part.m_pivot + rotate(Quat::fromAxisAngle(part.m_axis, part.m_widest), point - part.m_pivot);
}

TEST(VehicleCladdingTest, EndsAtTheFeetOfTheBody) {
    for (const BodyStyle style : {BodyStyle::HATCHBACK, BodyStyle::OFF_ROADER, BodyStyle::PICKUP}) {
        VehicleRecipe recipe = usual(style);
        recipe.m_cladding = Cladding::ARCHES;
        const VehicleFrame frame = frameOf(recipe);
        for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
            const VehicleShape shape = shapeOf(recipe, level);
            float lowest = 1.0f;
            for (const ShapeVertex& vertex : shape[Part::BODY].m_solid.m_vertices) {
                const float behind = frame.lastAxle().m_along - vertex.m_position.z;
                if (vertex.m_finish == Finish::TRIM && behind > 0.8f * frame.m_archRadius) {
                    lowest = std::min(lowest, vertex.m_position.y);
                }
            }

            EXPECT_GT(lowest, boundsOf(shape[Part::BUMPER_REAR].m_solid).min.y - 0.005f)
                << static_cast<int>(style) << ", " << level;
        }
    }
}

class VehicleRigTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(VehicleRigTest, OpensDoorsOutwards) {
    const VehicleRig rig = rigOf(GetParam().m_recipe);
    for (const Part part : {Part::DOOR_FRONT_LEFT, Part::DOOR_REAR_LEFT}) {
        if (rig[part].m_isThere) {
            const Vec3 edge = rig[part].m_pivot + Vec3{0.0f, 0.0f, -1.0f};
            EXPECT_GT(opened(rig[part], edge).x, edge.x + 0.7f);
        }
    }
    for (const Part part : {Part::DOOR_FRONT_RIGHT, Part::DOOR_REAR_RIGHT}) {
        if (rig[part].m_isThere) {
            const Vec3 edge = rig[part].m_pivot + Vec3{0.0f, 0.0f, -1.0f};
            EXPECT_LT(opened(rig[part], edge).x, edge.x - 0.7f);
        }
    }
}

TEST_P(VehicleRigTest, LiftsTheBonnetAtItsFront) {
    const RigPart bonnet = rigOf(GetParam().m_recipe)[Part::BONNET];

    const Vec3 edge = bonnet.m_pivot + Vec3{0.0f, 0.0f, 0.8f};

    EXPECT_GT(opened(bonnet, edge).y, edge.y + 0.4f);
}

INSTANTIATE_TEST_SUITE_P(EveryCar, VehicleRigTest, testing::ValuesIn(everyCar()), TestSupport::nameOf);

TEST(VehicleRigStyleTest, OpensTheRearTheWayItsStyleDoes) {
    const RigPart lid = rigOf(usual(BodyStyle::SALOON))[Part::BOOT];
    EXPECT_GT(opened(lid, lid.m_pivot + Vec3{0.0f, 0.0f, -0.6f}).y, lid.m_pivot.y + 0.4f);

    const RigPart tailgate = rigOf(usual(BodyStyle::HATCHBACK))[Part::BOOT];
    EXPECT_LT(opened(tailgate, tailgate.m_pivot + Vec3{0.0f, -0.8f, 0.0f}).z, tailgate.m_pivot.z - 0.6f);

    const RigPart flap = rigOf(usual(BodyStyle::PICKUP))[Part::BOOT];
    const Vec3 flapEdge = opened(flap, flap.m_pivot + Vec3{0.0f, 0.4f, 0.0f});
    EXPECT_LT(flapEdge.z, flap.m_pivot.z - 0.3f);
    EXPECT_LT(flapEdge.y, flap.m_pivot.y + 0.1f);

    const VehicleRig van = rigOf(usual(BodyStyle::VAN));
    const RigPart& left = van[Part::BOOT];
    const RigPart& right = van[Part::BOOT_RIGHT];
    EXPECT_LT(opened(left, left.m_pivot + Vec3{-0.6f, 0.0f, 0.0f}).z, left.m_pivot.z - 0.4f);
    EXPECT_LT(opened(right, right.m_pivot + Vec3{0.6f, 0.0f, 0.0f}).z, right.m_pivot.z - 0.4f);

    const VehicleRig lorry = rigOf(usual(BodyStyle::LORRY));
    const RigPart& leftOfBox = lorry[Part::BOOT];
    const RigPart& rightOfBox = lorry[Part::BOOT_RIGHT];
    EXPECT_LT(opened(leftOfBox, leftOfBox.m_pivot + Vec3{-0.6f, 0.0f, 0.0f}).z, leftOfBox.m_pivot.z - 0.4f);
    EXPECT_LT(opened(rightOfBox, rightOfBox.m_pivot + Vec3{0.6f, 0.0f, 0.0f}).z, rightOfBox.m_pivot.z - 0.4f);
}

TEST(VehicleRearDoorTest, HangsOnHingesThatItTurnsAround) {
    constexpr float NEAR_PIN = 0.025f;
    for (const auto& [style, least] : {std::pair{BodyStyle::VAN, 2}, {BodyStyle::LORRY, 3}}) {
        const VehicleRecipe recipe = usual(style);
        const VehicleRig rig = rigOf(recipe);
        for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
            const VehicleShape shape = shapeOf(recipe, level);
            for (const Part door : {Part::BOOT, Part::BOOT_RIGHT}) {
                const Vec3& pivot = rig[door].m_pivot;
                std::set<int> heights;
                for (const ShapeVertex& vertex : shape[door].m_solid.m_vertices) {
                    const Vec3 from = vertex.m_position - pivot;
                    if (std::hypot(from.x, from.z) < NEAR_PIN) {
                        heights.insert(static_cast<int>(std::floor(vertex.m_position.y / 0.15f)));
                    }
                }
                EXPECT_GE(static_cast<int>(heights.size()), least) << static_cast<int>(style) << ", " << level;
            }
        }
    }
}

TEST(VehicleRearDoorTest, OpensClearOfTheBodyOfALorry) {
    const VehicleRecipe recipe = usual(BodyStyle::LORRY);
    const RigPart rig = rigOf(recipe)[Part::BOOT];
    const float tail = frameOf(recipe).m_tail;
    const ShapeMesh door = shapeOf(recipe, 0)[Part::BOOT].m_solid;
    for (const float share : {0.1f, 0.3f, 0.6f, 1.0f}) {
        const Quat turn = Quat::fromAxisAngle(rig.m_axis, share * rig.m_widest);
        for (const ShapeVertex& vertex : door.m_vertices) {
            const Vec3 at = rig.m_pivot + rotate(turn, vertex.m_position - rig.m_pivot);
            EXPECT_TRUE(at.z < tail + 0.045f || at.x > rig.m_pivot.x) << share << ": " << at.x << ", " << at.z;
        }
    }
}

TEST(VehicleRearDoorTest, ShowsTheEmptyBoxOfALorryBehindThem) {
    const VehicleRecipe recipe = usual(BodyStyle::LORRY);
    const VehicleFrame frame = frameOf(recipe);
    const Vec3 middle = center(boundsOf(shapeOf(recipe, 0)[Part::BOOT].m_solid));
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(recipe, level);
        const auto nearestIn = [&](Part part) {
            const ShapeMesh& mesh = shape[part].m_solid;
            float nearest = 100.0f;
            for (std::size_t first = 0; first < mesh.m_indices.size(); first += 3) {
                const float away =
                    awayAlong(triangleOf(mesh, first), {middle.x, middle.y, frame.m_tail - 0.5f}, 2).value_or(-1.0f);
                nearest = away > 0.0f ? std::min(nearest, away) : nearest;
            }
            return nearest;
        };

        EXPECT_LT(nearestIn(Part::BOOT), 0.6f) << level;
        EXPECT_GT(nearestIn(Part::BODY), 0.5f + 0.8f * (frame.m_hullTail - frame.m_tail)) << level;
    }
}

TEST(VehicleRearDoorTest, HasItsHandleAndItsPlateOnDifferentDoorsOfAVan) {
    const VehicleShape shape = shapeOf(usual(BodyStyle::VAN), 1);
    const auto count = [&](Part part, Finish finish) {
        return std::ranges::count(shape[part].m_solid.m_vertices, finish, &ShapeVertex::m_finish);
    };

    EXPECT_GT(count(Part::BOOT, Finish::PLATE), 0);
    EXPECT_EQ(count(Part::BOOT_RIGHT, Finish::PLATE), 0);
    EXPECT_EQ(count(Part::BUMPER_REAR, Finish::PLATE), 0);
}

/// What a look into a vehicle meets first.
struct Sight {
    Finish m_finish = Finish::COUNT;
    std::uint32_t m_pattern = 0;
    /// Whether what it meets faces away, so that nothing is drawn there.
    bool m_isFromBehind = false;
};

/// The triangles of a vehicle whose doors are shut, to look at them from within.
class Surroundings final {
public:
    explicit Surroundings(const VehicleShape& shape) {
        for (const ShapePart& part : shape.m_parts) {
            for (const ShapeMesh* const mesh : {&part.m_solid, &part.m_glass}) {
                for (std::size_t first = 0; first < mesh->m_indices.size(); first += 3) {
                    const ShapeVertex& vertex = mesh->m_vertices[mesh->m_indices[first]];
                    m_triangles.push_back({triangleOf(*mesh, first), vertex.m_finish, vertex.m_pattern});
                }
            }
        }
    }

    /// What is seen from `eye` along `way`. Of the two sides of a sheet it is the one that faces `eye`.
    [[nodiscard]] Sight along(const Vec3& eye, const Vec3& way) const {
        constexpr float SAME = 1.0e-3f;
        Sight sight;
        float nearest = std::numeric_limits<float>::max();
        for (const Triangle& triangle : m_triangles) {
            const Vec3 one = triangle.m_corners[1] - triangle.m_corners[0];
            const Vec3 other = triangle.m_corners[2] - triangle.m_corners[0];
            const Vec3 beside = cross(way, other);
            const float size = dot(one, beside);
            const Vec3 from = eye - triangle.m_corners[0];
            const Vec3 below = cross(from, one);
            const float u = dot(from, beside) / size;
            const float v = dot(way, below) / size;
            const float away = dot(other, below) / size;
            const bool isHit = u >= 0.0f && v >= 0.0f && u + v <= 1.0f && away > SAME;
            const bool isOtherSide = sight.m_isFromBehind && size > 0.0f && away < nearest + SAME;
            const bool isSameSheet = !sight.m_isFromBehind && size < 0.0f && away > nearest - SAME;
            if (isHit && (away < nearest || isOtherSide) && !isSameSheet) {
                nearest = std::min(away, nearest);
                sight = {triangle.m_finish, triangle.m_pattern, size < 0.0f};
            }
        }
        return sight;
    }

    /// The share of the looks from `eye` to all sides that meet nothing or the back of something.
    [[nodiscard]] float shareOfHoles(const Vec3& eye) const {
        constexpr std::size_t LOOKS = 1500;
        std::size_t holes = 0;
        for (std::size_t look = 0; look < LOOKS; ++look) {
            const float up = 1.0f - (2.0f * static_cast<float>(look) + 1.0f) / LOOKS;
            const float around = 2.399963f * static_cast<float>(look);
            const float wide = std::sqrt(1.0f - up * up);
            const Sight sight = along(eye, {wide * std::cos(around), up, wide * std::sin(around)});
            const bool isPane = sight.m_finish == Finish::GLASS;
            holes += sight.m_finish == Finish::COUNT || (sight.m_isFromBehind && !isPane) ? 1U : 0U;
        }
        return static_cast<float>(holes) / LOOKS;
    }

private:
    struct Triangle {
        std::array<Vec3, 3> m_corners{};
        Finish m_finish = Finish::PAINT;
        std::uint32_t m_pattern = 0;
    };

    std::vector<Triangle> m_triangles;
};

/// The eyes of who sits with their hips at `hips`.
Vec3 eyesOf(const Vec3& hips) {
    return hips + Vec3{0.0f, 0.63f, 0.0f};
}

class VehicleCabinTest : public testing::TestWithParam<BodyStyle> {};

TEST_P(VehicleCabinTest, IsClosedAroundItsDriver) {
    const Vec3 eyes = eyesOf(rigOf(usual(GetParam())).m_driver);
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        EXPECT_LT(Surroundings(shapeOf(usual(GetParam()), level)).shareOfHoles(eyes), 0.004f) << level;
    }
}

TEST_P(VehicleCabinTest, ShowsItsDriverTheRoadAndTheInstruments) {
    const VehicleRig rig = rigOf(usual(GetParam()));
    const Vec3 eyes = eyesOf(rig.m_driver);
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(usual(GetParam()), level);
        const Surroundings around(shape);
        for (const float side : {-0.15f, 0.0f, 0.15f}) {
            EXPECT_EQ(around.along(eyes, normalize(Vec3{side, -0.06f, 1.0f})).m_finish, Finish::GLASS) << level;
        }
        Aabb gauges;
        for (const ShapeVertex& vertex : shape[Part::BODY].m_solid.m_vertices) {
            if (vertex.m_finish == Finish::SCREEN && vertex.m_pattern == 0) {
                gauges = merge(gauges, vertex.m_position);
            }
        }
        EXPECT_NEAR(center(gauges).x, rig.m_driver.x, 0.05f) << level;
        constexpr int STEPS = 10;
        int seen = 0;
        for (int step = 0; step < STEPS * STEPS; ++step) {
            const float beside = (static_cast<float>(step % STEPS) + 0.4f) / STEPS;
            const float up = (static_cast<float>(step / STEPS) + 0.3f) / STEPS;
            const Vec3 place{
                std::lerp(gauges.min.x, gauges.max.x, beside),
                std::lerp(gauges.min.y, gauges.max.y, up),
                std::lerp(gauges.max.z, gauges.min.z, up)};
            const Sight sight = around.along(eyes, place - eyes);
            seen += sight.m_finish == Finish::SCREEN && sight.m_pattern == 0 ? 1 : 0;
        }
        EXPECT_GT(seen, STEPS * STEPS / 2) << level;
    }
}

TEST_P(VehicleCabinTest, LeavesRoomForThoseInFront) {
    const VehicleRig rig = rigOf(usual(GetParam()));
    const std::array rooms{
        Aabb{{-0.16f, 0.09f, 0.0f}, {0.16f, 0.52f, 0.22f}},
        Aabb{{-0.09f, 0.55f, -0.06f}, {0.09f, 0.78f, 0.12f}},
        Aabb{{-0.16f, 0.05f, 0.0f}, {0.16f, 0.12f, 0.40f}}};
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(usual(GetParam()), level);
        for (const Vec3& hips : {rig.m_driver, rig.m_passenger}) {
            for (const Part part : {Part::BODY, Part::STEERING_WHEEL, Part::DOOR_FRONT_LEFT, Part::DOOR_FRONT_RIGHT}) {
                for (const ShapeVertex& vertex : shape[part].m_solid.m_vertices) {
                    const bool isInTheWay = std::ranges::any_of(
                        rooms, [&](const Aabb& room) { return contains(room, vertex.m_position - hips); });
                    ASSERT_TRUE(!isInTheWay || vertex.m_finish == Finish::SEAT)
                        << level << ": part " << static_cast<int>(part) << ", finish "
                        << static_cast<int>(vertex.m_finish) << " at " << vertex.m_position.x - hips.x << ", "
                        << vertex.m_position.y - hips.y << ", " << vertex.m_position.z - hips.z;
                }
            }
        }
    }
}

TEST_P(VehicleCabinTest, HasASteeringWheelWithoutCorners) {
    constexpr float WIDEST_STEP = 0.28f;
    const VehicleRig rig = rigOf(usual(GetParam()));
    const RigPart& wheel = rig[Part::STEERING_WHEEL];
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(usual(GetParam()), level);
        std::vector<float> around;
        for (const ShapeVertex& vertex : shape[Part::STEERING_WHEEL].m_solid.m_vertices) {
            const Vec3 from = vertex.m_position - wheel.m_pivot;
            if (length(from) > 0.15f) {
                around.push_back(std::atan2(from.x, dot(from, cross(wheel.m_axis, Vec3{1.0f, 0.0f, 0.0f}))));
            }
        }
        std::ranges::sort(around);
        float widest = 0.0f;
        for (std::size_t index = 1; index < around.size(); ++index) {
            widest = std::max(widest, around[index] - around[index - 1]);
        }
        EXPECT_LT(widest, WIDEST_STEP) << level;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Styles,
    VehicleCabinTest,
    testing::Values(
        BodyStyle::COUPE,
        BodyStyle::SALOON,
        BodyStyle::HATCHBACK,
        BodyStyle::ESTATE,
        BodyStyle::OFF_ROADER,
        BodyStyle::PICKUP,
        BodyStyle::VAN,
        BodyStyle::LORRY));

TEST(VehicleHoldTest, IsClosedAroundWhoStandsInAVan) {
    const VehicleRecipe recipe = usual(BodyStyle::VAN);
    const VehicleFrame frame = frameOf(recipe);
    const Vec3 eyes{0.0f, frame.floorHeight() + 0.8f, 0.5f * (frame.m_doorSeams[2] + frame.m_hullTail)};
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        EXPECT_LT(Surroundings(shapeOf(recipe, level)).shareOfHoles(eyes), 0.004f) << level;
    }
}

TEST(VehicleRigStyleTest, SeatsTheDriverBehindTheSteeringWheel) {
    VehicleRecipe recipe;
    const VehicleRig fromLeft = rigOf(recipe);
    recipe.m_steersFromRight = true;
    const VehicleRig fromRight = rigOf(recipe);

    EXPECT_GT(fromLeft.m_driver.x, 0.2f);
    EXPECT_NEAR(fromLeft[Part::STEERING_WHEEL].m_pivot.x, fromLeft.m_driver.x, 0.05f);
    EXPECT_GT(fromLeft[Part::STEERING_WHEEL].m_pivot.z, fromLeft.m_driver.z);
    EXPECT_FLOAT_EQ(fromRight.m_driver.x, -fromLeft.m_driver.x);
    EXPECT_FLOAT_EQ(fromRight.m_passenger.x, -fromLeft.m_passenger.x);
}

TEST(VehicleRigStyleTest, HangsAMirrorOnEveryFrontDoor) {
    for (std::size_t style = 0; style < static_cast<std::size_t>(BodyStyle::SCOOTER); ++style) {
        const VehicleRecipe recipe = usual(static_cast<BodyStyle>(style));
        const VehicleRig rig = rigOf(recipe);
        const VehicleShape shape = shapeOf(recipe, 1);
        const Aabb left = boundsOf(shape[Part::MIRROR_LEFT].m_solid);
        const Aabb right = boundsOf(shape[Part::MIRROR_RIGHT].m_solid);
        const Aabb door = boundsOf(shape[Part::DOOR_FRONT_LEFT].m_solid);

        EXPECT_EQ(rig[Part::MIRROR_LEFT].m_carrier, Part::DOOR_FRONT_LEFT) << style;
        EXPECT_EQ(rig[Part::MIRROR_RIGHT].m_carrier, Part::DOOR_FRONT_RIGHT) << style;
        EXPECT_TRUE(rig[Part::MIRROR_LEFT].m_isThere && rig[Part::MIRROR_LEFT].m_comesOff) << style;
        EXPECT_GT(left.max.x, door.max.x + 0.1f) << style;
        EXPECT_LT(left.min.x, door.max.x) << style;
        EXPECT_NEAR(left.max.x, -right.min.x, 0.001f) << style;
        EXPECT_TRUE(contains(left, rig[Part::MIRROR_LEFT].m_pivot)) << style;
    }
}

TEST(VehicleNoseTest, HasEveryGrilleAndBumperInFrontOfItsPaint) {
    constexpr float NOSE = 1.0f;
    for (const BodyStyle style : {BodyStyle::SALOON, BodyStyle::PICKUP}) {
        for (std::size_t grille = 1; grille < static_cast<std::size_t>(Grille::COUNT); ++grille) {
            for (std::size_t bumper = 0; bumper < static_cast<std::size_t>(Bumper::COUNT); ++bumper) {
                for (const std::size_t level : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
                    SCOPED_TRACE(testing::Message() << static_cast<int>(style) << ' ' << grille << ' ' << bumper);
                    VehicleRecipe recipe = usual(style);
                    recipe.m_grille = static_cast<Grille>(grille);
                    recipe.m_frontBumper = static_cast<Bumper>(bumper);
                    recipe.m_rearBumper = static_cast<Bumper>(bumper);
                    const VehicleShape shape = shapeOf(recipe, level);

                    expectWellFormed(shape[Part::BODY].m_solid, "body");
                    expectWellFormed(shape[Part::BUMPER_FRONT].m_solid, "front bumper");
                    expectWellFormed(shape[Part::BUMPER_REAR].m_solid, "rear bumper");
                    EXPECT_LT(shareBehindPaint(shape, Finish::GRILLE, NOSE), 0.05f) << level;
                }
            }
        }
    }
}

TEST(VehicleNoseTest, HasItsGrilleAboveABumperThatStandsOut) {
    VehicleRecipe recipe = usual(BodyStyle::PICKUP);
    for (const Grille grille : {Grille::WIDE, Grille::TALL, Grille::TWIN, Grille::MESH}) {
        recipe.m_grille = grille;
        const VehicleShape shape = shapeOf(recipe, 0);
        const float top = boundsOf(shape[Part::BUMPER_FRONT].m_solid).max.y;
        float lowest = top + 1.0f;
        for (const ShapeVertex& vertex : shape[Part::BODY].m_solid.m_vertices) {
            if (vertex.m_finish == Finish::GRILLE) {
                lowest = std::min(lowest, vertex.m_position.y);
            }
        }

        EXPECT_GT(lowest, top - 0.005f) << static_cast<int>(grille);
        EXPECT_LT(lowest, top + 0.30f) << static_cast<int>(grille);
    }
}

TEST(VehicleNoseTest, HasLensesInFrontOfTheHousingsOfItsHeadLamps) {
    for (const BodyStyle style : {BodyStyle::COUPE, BodyStyle::PICKUP, BodyStyle::VAN}) {
        for (const auto& [lamps, count] : {std::pair{HeadLamps::SWEPT, 4u}, {HeadLamps::SLIM, 6u}}) {
            for (std::size_t level = 0; level < 3; ++level) {
                SCOPED_TRACE(testing::Message() << static_cast<int>(style) << ' ' << level);
                VehicleRecipe recipe = usual(style);
                recipe.m_headLamps = lamps;
                recipe.m_frontBumper = Bumper::PAINTED;
                const VehicleShape shape = shapeOf(recipe, level);
                const ShapeMesh& body = shape[Part::BODY].m_solid;
                std::vector<std::array<Vec3, 3>> housings;
                std::set<std::tuple<float, float>> middles;
                std::vector<Vec3> glass;
                for (std::size_t first = 0; first < body.m_indices.size(); first += 3) {
                    const ShapeVertex& vertex = body.m_vertices[body.m_indices[first]];
                    if (vertex.m_finish == Finish::HEAD_LAMP && vertex.m_pattern == static_cast<std::uint32_t>(lamps)) {
                        housings.push_back(triangleOf(body, first));
                    }
                }
                for (const ShapeVertex& vertex : body.m_vertices) {
                    if (vertex.m_finish == Finish::HEAD_LAMP && vertex.m_pattern > static_cast<std::uint32_t>(lamps)) {
                        glass.push_back(vertex.m_position);
                        if (length(vertex.m_place) < 1.0e-4f) {
                            middles.insert({vertex.m_position.x, vertex.m_position.y});
                        }
                    }
                }

                EXPECT_EQ(middles.size(), count);
                EXPECT_TRUE(std::ranges::none_of(glass, [&](const Vec3& point) {
                    return std::ranges::any_of(housings, [&](const std::array<Vec3, 3>& corners) {
                        return awayAlong(corners, point, 2).value_or(-1.0f) > 0.0f;
                    });
                }));
            }
        }
    }
}

TEST(VehicleTailTest, HasAShelfPressedIntoTheTailgateOfAPickup) {
    const VehicleRecipe recipe = usual(BodyStyle::PICKUP);
    for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
        const VehicleShape shape = shapeOf(recipe, level);
        const ShapeMesh& gate = shape[Part::BOOT].m_solid;
        std::vector<Vec3> folds = foldsOf(gate, {0.0f, 0.0f, -1.0f}, 20.0f);
        std::erase_if(folds, [](const Vec3& fold) { return std::abs(fold.x) > 0.5f; });
        ASSERT_FALSE(folds.empty()) << level;
        const auto [left, right] = std::ranges::minmax(folds, {}, &Vec3::x);
        const auto [low, high] = std::ranges::minmax(folds, {}, &Vec3::y);
        const Aabb whole = boundsOf(gate);

        EXPECT_GT(right.x - left.x, 0.7f) << level;
        EXPECT_GT(low.y, whole.min.y + 0.25f * (whole.max.y - whole.min.y)) << level;
        EXPECT_GT(high.y, low.y + 0.01f) << level;
    }
}

TEST(VehicleTailTest, HasExhaustsThatAreSeenFromBehind) {
    constexpr float RADIUS = 0.033f;
    constexpr std::size_t POINTS = 16;
    for (const BodyStyle style :
         {BodyStyle::COUPE, BodyStyle::SALOON, BodyStyle::OFF_ROADER, BodyStyle::PICKUP, BodyStyle::VAN}) {
        for (std::size_t bumper = 0; bumper < static_cast<std::size_t>(Bumper::COUNT); ++bumper) {
            for (const Exhaust exhaust : {Exhaust::SINGLE, Exhaust::QUAD}) {
                SCOPED_TRACE(
                    testing::Message() << static_cast<int>(style) << ' ' << bumper << ' ' << static_cast<int>(exhaust));
                VehicleRecipe recipe = usual(style);
                recipe.m_rearBumper = static_cast<Bumper>(bumper);
                recipe.m_exhaust = exhaust;
                recipe.m_sills = Sills::PLAIN;
                const VehicleShape shape = shapeOf(recipe, 1);
                const VehicleRig rig = rigOf(recipe);
                std::vector<std::array<Vec3, 3>> metal;
                for (const ShapePart& part : shape.m_parts) {
                    for (std::size_t first = 0; first < part.m_solid.m_indices.size(); first += 3) {
                        if (part.m_solid.m_vertices[part.m_solid.m_indices[first]].m_finish != Finish::RUBBER) {
                            metal.push_back(triangleOf(part.m_solid, first));
                        }
                    }
                }
                for (std::size_t index = 0; index < rig.m_exhaustCount; ++index) {
                    std::size_t hidden = 0;
                    for (std::size_t point = 0; point < POINTS; ++point) {
                        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(point) / POINTS;
                        const Vec3 behind{RADIUS * std::cos(angle), RADIUS * std::sin(angle), -0.002f};
                        hidden += std::ranges::any_of(metal, [&](const std::array<Vec3, 3>& corners) {
                            return awayAlong(corners, rig.m_exhausts[index] + behind, 2).value_or(1.0f) < 0.0f;
                        });
                    }
                    EXPECT_LE(hidden, POINTS / 8) << index;
                }
            }
        }
    }
}

TEST(VehicleRigStyleTest, HasMirrorsOfTheSizeOfRealOnes) {
    for (std::size_t style = 0; style < static_cast<std::size_t>(BodyStyle::SCOOTER); ++style) {
        const Aabb mirror = boundsOf(shapeOf(usual(static_cast<BodyStyle>(style)), 0)[Part::MIRROR_LEFT].m_solid);
        const Vec3 size = mirror.max - mirror.min;

        EXPECT_TRUE(size.x > 0.20f && size.x < 0.40f) << style << ": " << size.x;
        EXPECT_TRUE(size.y > 0.15f && size.y < 0.45f) << style << ": " << size.y;
        EXPECT_TRUE(size.z > 0.14f && size.z < 0.24f) << style << ": " << size.z;
    }
}

TEST(VehicleMirrorTest, HasGlassThatFollowsTheOutlineOfItsHousing) {
    constexpr float RIM = 0.004f;
    constexpr float CORNER = 0.012f;
    for (std::size_t style = 0; style < static_cast<std::size_t>(BodyStyle::SCOOTER); ++style) {
        for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
            const ShapeMesh mirror = shapeOf(usual(static_cast<BodyStyle>(style)), level)[Part::MIRROR_LEFT].m_solid;
            const Aabb housing = boundsOf(mirror);
            Aabb glass;
            for (const ShapeVertex& vertex : mirror.m_vertices) {
                glass = vertex.m_finish == Finish::MIRROR ? merge(glass, vertex.m_position) : glass;
            }
            const auto isAtCorner = [&](const ShapeVertex& vertex) {
                const Vec3& at = vertex.m_position;
                return vertex.m_finish == Finish::MIRROR && std::min(at.x - glass.min.x, glass.max.x - at.x) < CORNER &&
                       std::min(at.y - glass.min.y, glass.max.y - at.y) < CORNER;
            };
            SCOPED_TRACE(testing::Message() << style << ", " << level);

            EXPECT_GT(glass.max.x - glass.min.x, 0.12f);
            EXPECT_LT(glass.max.x, housing.max.x - RIM);
            EXPECT_LT(glass.max.y, housing.max.y - RIM);
            EXPECT_GT(glass.min.y, housing.min.y + RIM);
            EXPECT_EQ(std::ranges::count_if(mirror.m_vertices, isAtCorner), 0);
        }
    }
}

TEST(VehicleMirrorTest, HidesNothingOfItsGlassFromBehind) {
    for (std::size_t style = 0; style < static_cast<std::size_t>(BodyStyle::SCOOTER); ++style) {
        for (std::size_t level = 0; level < FIRST_WHOLE_LEVEL; ++level) {
            const ShapeMesh mirror = shapeOf(usual(static_cast<BodyStyle>(style)), level)[Part::MIRROR_LEFT].m_solid;
            std::vector<Vec3> glass;
            std::vector<std::array<Vec3, 3>> others;
            for (std::size_t first = 0; first < mirror.m_indices.size(); first += 3) {
                const std::array<Vec3, 3> corners = triangleOf(mirror, first);
                if (mirror.m_vertices[mirror.m_indices[first]].m_finish == Finish::MIRROR) {
                    glass.push_back((corners[0] + corners[1] + corners[2]) / 3.0f);
                } else {
                    others.push_back(corners);
                }
            }
            const auto isHidden = [&](const Vec3& point) {
                return std::ranges::any_of(others, [&](const std::array<Vec3, 3>& corners) {
                    return awayAlong(corners, point, 2).value_or(1.0f) < 0.0f;
                });
            };

            EXPECT_FALSE(glass.empty()) << style << ", " << level;
            EXPECT_EQ(std::ranges::count_if(glass, isHidden), 0) << style << ", " << level;
        }
    }
}

TEST(VehicleNoseTest, StandsBehindTheBumperOfWhatDrivesOffRoads) {
    for (const BodyStyle style : {BodyStyle::OFF_ROADER, BodyStyle::PICKUP}) {
        for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
            VehicleRecipe recipe = usual(style);
            recipe.m_grille = Grille::NONE;
            const VehicleShape shape = shapeOf(recipe, level);
            const bool isWhole = level >= FIRST_WHOLE_LEVEL;
            const ShapeMesh& body = shape[Part::BODY].m_solid;
            const ShapeMesh& bumper = shape[isWhole ? Part::BODY : Part::BUMPER_FRONT].m_solid;
            const VehicleFrame frame = frameOf(recipe);
            const float seam = std::lerp(frame.m_sill, frame.m_waist.at(frame.m_nose), 0.52f);

            const float below = aheadBetween(bumper, frame.m_sill + 0.10f, seam + 0.02f);
            const float above = aheadBetween(body, seam + 0.12f, seam + 0.45f);

            EXPECT_GT(below - above, 0.04f) << static_cast<int>(style) << ", " << level;
            EXPECT_LT(below - above, 0.20f) << static_cast<int>(style) << ", " << level;
        }
    }
}

TEST(VehicleRigStyleTest, JoinsTheExhaustsOfALorryToItsCab) {
    const VehicleRecipe recipe = usual(BodyStyle::LORRY);
    const Vec3 end = rigOf(recipe).m_exhausts[0];
    const VehicleShape shape = shapeOf(recipe, 0);
    float furthest = end.z;
    for (const ShapeVertex& vertex : shape.m_parts[static_cast<std::size_t>(Part::BODY)].m_solid.m_vertices) {
        const Vec3 from = vertex.m_position - end;
        if (vertex.m_finish == Finish::STEEL && std::hypot(from.x, from.y) < 0.1f) {
            furthest = std::max(furthest, vertex.m_position.z);
        }
    }

    EXPECT_GT(furthest, frameOf(recipe).m_hullTail);
    EXPECT_LT(end.x, frameOf(recipe).halfWidthAt(frameOf(recipe).m_hullTail));
}

TEST(VehicleRigStyleTest, HasAsManyExhaustsAsAsked) {
    VehicleRecipe recipe;
    for (const auto& [exhaust, count] :
         {std::pair{Exhaust::NONE, 0u}, {Exhaust::SINGLE, 1u}, {Exhaust::TWIN, 2u}, {Exhaust::QUAD, 4u}}) {
        recipe.m_exhaust = exhaust;
        EXPECT_EQ(rigOf(recipe).m_exhaustCount, count);
    }
}

}  // namespace
}  // namespace MakersDozen::Vehicles
