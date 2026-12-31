#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "ObstacleShape.h"

namespace MakersDozen::Driving {
namespace {

using Junk::Core::Aabb;
using Junk::Core::Vec3;

/// How much larger than they are triangles count, against their size, so that no ray slips through between two of them.
constexpr float SEAM = 0.0001f;

/// How far along `way` from `from` the triangle with the corners `at`, larger by `seam`, is hit, or nothing.
std::optional<float> hitOf(const ObstacleCorner* at, const Vec3& from, const Vec3& way, float seam) {
    const Vec3 first = at[1].m_position - at[0].m_position;
    const Vec3 second = at[2].m_position - at[0].m_position;
    const Vec3 beside = cross(way, second);
    const float volume = dot(first, beside);
    if (std::abs(volume) < 1.0e-9f) {
        return std::nullopt;
    }
    const Vec3 out = from - at[0].m_position;
    const Vec3 over = cross(out, first);
    const float u = dot(out, beside) / volume;
    const float v = dot(way, over) / volume;
    const float away = dot(second, over) / volume;
    return u >= -seam && v >= -seam && u + v <= 1.0f + seam && away > 0.0f ? std::optional(away) : std::nullopt;
}

class ObstacleShapeTest : public testing::TestWithParam<std::uint32_t> {
protected:
    [[nodiscard]] static ObstacleKind kind() {
        return static_cast<ObstacleKind>(GetParam());
    }

    std::vector<ObstaclePiece> m_pieces = piecesOf(kind());
};

TEST_P(ObstacleShapeTest, CollidesWhereItIsSeen) {
    Aabb seen{};
    for (const ObstaclePiece& piece : m_pieces) {
        ASSERT_FALSE(piece.m_corners.empty());
        ASSERT_EQ(piece.m_corners.size() % 3, 0U);
        for (const ObstacleCorner& corner : piece.m_corners) {
            seen = merge(seen, Aabb{.min = corner.m_position, .max = corner.m_position});
        }
    }
    const std::optional<Junk::Physics::Shape> shape = collisionOf(kind());
    ASSERT_TRUE(shape.has_value());
    const Aabb solid = shape->localBounds();
    EXPECT_LT(length(seen.min - solid.min), 0.03f);
    EXPECT_LT(length(seen.max - solid.max), 0.03f);
    const bool standsInWater = kind() == ObstacleKind::JETTY || kind() == ObstacleKind::ROCK ||
                               kind() == ObstacleKind::QUAY || kind() == ObstacleKind::PIER;
    EXPECT_TRUE(standsInWater ? solid.min.y < -1.0f : std::abs(solid.min.y) < 0.001f);
}

TEST_P(ObstacleShapeTest, ShowsItsOutside) {
    for (const ObstaclePiece& piece : m_pieces) {
        for (std::size_t first = 0; first < piece.m_corners.size(); first += 3) {
            const ObstacleCorner* const at = &piece.m_corners[first];
            const Vec3 across = cross(at[1].m_position - at[0].m_position, at[2].m_position - at[0].m_position);
            for (std::size_t corner = 0; corner < 3; ++corner) {
                EXPECT_NEAR(length(at[corner].m_normal), 1.0f, 0.001f);
                EXPECT_GE(dot(at[corner].m_normal, across), 0.0f);
            }
        }
    }
}

TEST_P(ObstacleShapeTest, IsShadedAsItIsShaped) {
    for (const ObstaclePiece& piece : m_pieces) {
        for (std::size_t first = 0; first < piece.m_corners.size(); first += 3) {
            const ObstacleCorner* const at = &piece.m_corners[first];
            const Vec3 across = cross(at[1].m_position - at[0].m_position, at[2].m_position - at[0].m_position);
            const Vec3 shaded = at[0].m_normal + at[1].m_normal + at[2].m_normal;
            EXPECT_GT(dot(normalize(shaded), normalize(across)), 0.995f);
        }
    }
}

TEST_P(ObstacleShapeTest, HasNoHolesSeenFromAbove) {
    constexpr int VIEWS = 24;
    constexpr int STEPS = 9;
    constexpr float NOWHERE = 1000.0f;
    constexpr float APART = 0.005f;
    const Aabb bounds = collisionOf(kind())->localBounds();
    const float away = std::max(8.0f, 1.2f * length(bounds.max - bounds.min));
    int hits = 0;
    for (int view = 0; view < VIEWS; ++view) {
        const float turn = 2.4f * static_cast<float>(view);
        const Vec3 eye = Vec3{std::sin(turn), 0.3f + 0.1f * static_cast<float>(view), std::cos(turn)} * away;
        for (int step = 0; step < STEPS * STEPS * STEPS; ++step) {
            const auto share = [](int index) {
                return (static_cast<float>(index) + 0.37f) / static_cast<float>(STEPS);
            };
            const Vec3 span = bounds.max - bounds.min;
            const Vec3 target = bounds.min + Vec3{
                                                 span.x * share(step % STEPS),
                                                 span.y * share(step / STEPS % STEPS),
                                                 span.z * share(step / (STEPS * STEPS))};
            const Vec3 way = normalize(target - eye);
            float outside = NOWHERE;
            float inside = NOWHERE;
            for (const ObstaclePiece& piece : m_pieces) {
                for (std::size_t first = 0; first < piece.m_corners.size(); first += 3) {
                    const ObstacleCorner* const at = &piece.m_corners[first];
                    const Vec3 across = cross(at[1].m_position - at[0].m_position, at[2].m_position - at[0].m_position);
                    const bool isInside = dot(across, way) > 0.0f;
                    float& nearest = isInside ? inside : outside;
                    nearest = std::min(nearest, hitOf(at, eye, way, isInside ? -SEAM : SEAM).value_or(NOWHERE));
                }
            }
            hits += outside < NOWHERE ? 1 : 0;
            ASSERT_GT(inside, outside - APART) << "view " << view << " step " << step;
        }
    }
    EXPECT_GT(hits, VIEWS * STEPS);
}

TEST(ObstacleWeightTest, SaysWhatGivesWay) {
    for (const ObstacleKind kind :
         {ObstacleKind::WALL,   ObstacleKind::HIGH_WALL, ObstacleKind::MAST,     ObstacleKind::POST,
          ObstacleKind::RAMP,   ObstacleKind::JETTY,     ObstacleKind::ROCK,     ObstacleKind::QUAY,
          ObstacleKind::HANGAR, ObstacleKind::TOWER,     ObstacleKind::WINDSOCK, ObstacleKind::HOOP,
          ObstacleKind::TREE,   ObstacleKind::HURDLE,    ObstacleKind::LOW_WALL, ObstacleKind::PLATFORM,
          ObstacleKind::LEDGE,  ObstacleKind::STAIRS,    ObstacleKind::BENCH,    ObstacleKind::TABLE,
          ObstacleKind::PIER}) {
        EXPECT_EQ(weightOf(kind), 0.0f);
    }
    for (const ObstacleKind kind :
         {ObstacleKind::CRATE, ObstacleKind::BARREL, ObstacleKind::CONE, ObstacleKind::BUOY, ObstacleKind::TARGET}) {
        EXPECT_GT(weightOf(kind), 0.0f);
    }
}

TEST(TargetPointsTest, CountsTheRingThatIsHit) {
    const Aabb board = collisionOf(ObstacleKind::TARGET)->localBounds();
    const float middle = board.max.y - 0.45f;
    constexpr float FRONT = 0.035f;
    EXPECT_EQ(targetPoints({0.0f, middle, FRONT}), 10);
    EXPECT_EQ(targetPoints({0.12f, middle, FRONT}), 8);
    EXPECT_EQ(targetPoints({0.0f, middle - 0.43f, FRONT}), 2);
    EXPECT_EQ(targetPoints({0.0f, middle - 0.50f, FRONT}), 0);
    EXPECT_EQ(targetPoints({0.0f, middle, -FRONT}), 0);
}

TEST(MarkShapeTest, LiesFlatAndLooksOutOfTheSurface) {
    for (const MarkKind kind : {MarkKind::HOLE, MarkKind::CUT}) {
        for (const ObstaclePiece& piece : piecesOf(kind)) {
            ASSERT_FALSE(piece.m_corners.empty());
            for (std::size_t first = 0; first < piece.m_corners.size(); first += 3) {
                const ObstacleCorner* const at = &piece.m_corners[first];
                EXPECT_GT(cross(at[1].m_position - at[0].m_position, at[2].m_position - at[0].m_position).z, 0.0f);
                EXPECT_EQ(at[0].m_position.z, 0.0f);
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Kinds, ObstacleShapeTest, testing::Range(0U, static_cast<std::uint32_t>(ObstacleKind::COUNT)));

}  // namespace
}  // namespace MakersDozen::Driving
