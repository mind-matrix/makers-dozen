#include "ObstacleShape.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Vec3;
using Physics::Shape;

namespace {

constexpr float FULL_TURN = 2.0f * std::numbers::pi_v<float>;
constexpr int SIDES = 20;

constexpr Vec3 CONCRETE{0.42f, 0.41f, 0.39f};
constexpr Vec3 YELLOW{0.72f, 0.46f, 0.02f};
constexpr Vec3 BLACK{0.02f, 0.02f, 0.02f};
constexpr Vec3 WHITE{0.75f, 0.75f, 0.73f};
constexpr Vec3 RED{0.52f, 0.03f, 0.02f};
constexpr Vec3 ORANGE{0.80f, 0.13f, 0.01f};
constexpr Vec3 TIMBER{0.36f, 0.23f, 0.11f};
constexpr Vec3 DARK_TIMBER{0.24f, 0.14f, 0.06f};
constexpr Vec3 BLUE{0.03f, 0.11f, 0.32f};

/// Half the measures of the obstacles.
constexpr Vec3 WALL{3.0f, 0.75f, 0.4f};
constexpr float POST_RADIUS = 0.11f;
constexpr float POST_HEIGHT = 2.6f;
constexpr Vec3 RAMP{1.7f, 0.9f, 2.6f};
constexpr float CRATE = 0.45f;
constexpr float BARREL_RADIUS = 0.29f;
constexpr float BARREL_HEIGHT = 0.88f;
constexpr float CONE_HEIGHT = 0.72f;
constexpr float CONE_FOOT = 0.20f;
constexpr float CONE_TIP = 0.035f;
constexpr float CONE_PLATE = 0.03f;

/// Collects triangles.
class PieceBuilder final {
public:
    PieceBuilder(const Vec3& colour, float roughness) : m_piece{.m_colour = colour, .m_roughness = roughness} {
    }

    /// A flat face with corners anticlockwise from outside.
    PieceBuilder& face(std::initializer_list<Vec3> corners) {
        const Vec3* const at = corners.begin();
        const Vec3 normal = normalize(cross(at[1] - at[0], at[2] - at[0]));
        for (std::size_t index = 2; index < corners.size(); ++index) {
            for (const std::size_t corner : {std::size_t{0}, index - 1, index}) {
                m_piece.m_corners.push_back({.m_position = at[corner], .m_normal = normal});
            }
        }
        return *this;
    }

    PieceBuilder& box(const Vec3& middle, const Vec3& half) {
        const auto at = [&](float x, float y, float z) { return middle + Vec3{x * half.x, y * half.y, z * half.z}; };
        face({at(-1, -1, 1), at(1, -1, 1), at(1, 1, 1), at(-1, 1, 1)});
        face({at(1, -1, -1), at(-1, -1, -1), at(-1, 1, -1), at(1, 1, -1)});
        face({at(1, -1, 1), at(1, -1, -1), at(1, 1, -1), at(1, 1, 1)});
        face({at(-1, -1, -1), at(-1, -1, 1), at(-1, 1, 1), at(-1, 1, -1)});
        return face({at(-1, 1, 1), at(1, 1, 1), at(1, 1, -1), at(-1, 1, -1)});
    }

    /// The side of a round thing from the height `low` to `high`, `lowRadius` and `highRadius` wide there.
    PieceBuilder& round(float low, float lowRadius, float high, float highRadius) {
        const float lean = (lowRadius - highRadius) / (high - low);
        const auto corner = [&](int side, bool isHigh) {
            const float angle = FULL_TURN * static_cast<float>(side) / static_cast<float>(SIDES);
            const Vec3 out{std::sin(angle), 0.0f, std::cos(angle)};
            const Vec3 position = out * (isHigh ? highRadius : lowRadius) + Vec3{0.0f, isHigh ? high : low, 0.0f};
            return ObstacleCorner{.m_position = position, .m_normal = normalize(out + Vec3{0.0f, lean, 0.0f})};
        };
        for (int side = 0; side < SIDES; ++side) {
            const std::array<ObstacleCorner, 4> square{
                corner(side, false), corner(side + 1, false), corner(side + 1, true), corner(side, true)};
            for (const std::size_t index : {0U, 1U, 2U, 0U, 2U, 3U}) {
                m_piece.m_corners.push_back(square[index]);
            }
        }
        return *this;
    }

    /// A round lid at the height `height`, seen from above.
    PieceBuilder& lid(float height, float radius) {
        const auto corner = [&](int side) {
            const float angle = FULL_TURN * static_cast<float>(side) / static_cast<float>(SIDES);
            return Vec3{radius * std::sin(angle), height, radius * std::cos(angle)};
        };
        for (int side = 0; side < SIDES; ++side) {
            face({Vec3{0.0f, height, 0.0f}, corner(side), corner(side + 1)});
        }
        return *this;
    }

    [[nodiscard]] ObstaclePiece take() {
        return std::move(m_piece);
    }

private:
    ObstaclePiece m_piece{};
};

std::vector<ObstaclePiece> wall() {
    constexpr float BAND = 0.16f;
    constexpr int BLOCKS = 12;
    const float block = 2.0f * WALL.x / static_cast<float>(BLOCKS);
    PieceBuilder yellow(YELLOW, 0.6f);
    PieceBuilder black(BLACK, 0.6f);
    for (int index = 0; index < BLOCKS; ++index) {
        const Vec3 middle{-WALL.x + (static_cast<float>(index) + 0.5f) * block, 2.0f * WALL.y - BAND, 0.0f};
        (index % 2 == 0 ? yellow : black).box(middle, {0.5f * block, BAND, WALL.z});
    }
    const float below = WALL.y - BAND;
    return {
        PieceBuilder(CONCRETE, 0.92f).box({0.0f, below, 0.0f}, {WALL.x, below, WALL.z}).take(),
        yellow.take(),
        black.take()};
}

std::vector<ObstaclePiece> post() {
    constexpr int BANDS = 6;
    PieceBuilder red(RED, 0.45f);
    PieceBuilder white(WHITE, 0.45f);
    for (int band = 0; band < BANDS; ++band) {
        const float low = POST_HEIGHT * static_cast<float>(band) / static_cast<float>(BANDS);
        const float high = POST_HEIGHT * static_cast<float>(band + 1) / static_cast<float>(BANDS);
        (band % 2 == 0 ? red : white).round(low, POST_RADIUS, high, POST_RADIUS);
    }
    white.lid(POST_HEIGHT, POST_RADIUS);
    return {red.take(), white.take()};
}

/// The corners of a ramp that lies on the road, those on top last.
std::array<Vec3, 6> rampCorners() {
    return {{
        {RAMP.x, 0.0f, -RAMP.z},
        {-RAMP.x, 0.0f, -RAMP.z},
        {RAMP.x, 0.0f, RAMP.z},
        {-RAMP.x, 0.0f, RAMP.z},
        {RAMP.x, RAMP.y, RAMP.z},
        {-RAMP.x, RAMP.y, RAMP.z},
    }};
}

std::vector<ObstaclePiece> ramp() {
    const std::array<Vec3, 6> at = rampCorners();
    const auto up = [&](float across, float along) {
        const Vec3 lift{0.0f, 0.004f, 0.0f};
        return lerp(lerp(at[0], at[4], along), lerp(at[1], at[5], along), across) + lift;
    };
    PieceBuilder marks(YELLOW, 0.6f);
    for (const float from : {0.12f, 0.40f, 0.68f}) {
        marks.face({up(0.12f, from), up(0.5f, from + 0.14f), up(0.5f, from + 0.22f), up(0.12f, from + 0.08f)});
        marks.face({up(0.5f, from + 0.14f), up(0.88f, from), up(0.88f, from + 0.08f), up(0.5f, from + 0.22f)});
    }
    return {
        PieceBuilder(CONCRETE, 0.92f)
            .face({at[0], at[1], at[5], at[4]})
            .face({at[2], at[4], at[5], at[3]})
            .face({at[0], at[4], at[2]})
            .face({at[1], at[3], at[5]})
            .take(),
        marks.take()};
}

std::vector<ObstaclePiece> crate() {
    constexpr float BOARD = 0.055f;
    constexpr float PROUD = 0.012f;
    PieceBuilder frame(DARK_TIMBER, 0.85f);
    for (const float side : {-1.0f, 1.0f}) {
        for (const float edge : {-1.0f, 1.0f}) {
            const float out = side * (CRATE - BOARD);
            const float beside = edge * (CRATE - BOARD);
            const float thick = BOARD + PROUD;
            frame.box({out, CRATE, beside}, {thick, CRATE + PROUD, thick});
            frame.box({0.0f, CRATE + out, beside}, {CRATE, thick, thick});
            frame.box({out, CRATE + beside, 0.0f}, {thick, thick, CRATE});
        }
    }
    return {PieceBuilder(TIMBER, 0.85f).box({0.0f, CRATE, 0.0f}, {CRATE, CRATE, CRATE}).take(), frame.take()};
}

std::vector<ObstaclePiece> barrel() {
    constexpr float RIB = 0.012f;
    constexpr float RIB_HEIGHT = 0.025f;
    PieceBuilder body(BLUE, 0.42f);
    body.round(0.0f, BARREL_RADIUS - RIB, BARREL_HEIGHT, BARREL_RADIUS - RIB);
    for (const float middle : {RIB_HEIGHT, BARREL_HEIGHT / 3.0f, BARREL_HEIGHT / 1.5f, BARREL_HEIGHT - RIB_HEIGHT}) {
        body.round(middle - RIB_HEIGHT, BARREL_RADIUS - RIB, middle, BARREL_RADIUS);
        body.round(middle, BARREL_RADIUS, middle + RIB_HEIGHT, BARREL_RADIUS - RIB);
    }
    body.lid(BARREL_HEIGHT, BARREL_RADIUS - RIB);
    return {body.take()};
}

std::vector<ObstaclePiece> cone() {
    const auto radiusAt = [](float share) { return 0.75f * CONE_FOOT + (CONE_TIP - 0.75f * CONE_FOOT) * share; };
    const auto band = [&](PieceBuilder& builder, float from, float to) {
        const float rise = CONE_HEIGHT - CONE_PLATE;
        builder.round(CONE_PLATE + rise * from, radiusAt(from), CONE_PLATE + rise * to, radiusAt(to));
    };
    PieceBuilder orange(ORANGE, 0.6f);
    PieceBuilder white(WHITE, 0.5f);
    orange.box({0.0f, 0.5f * CONE_PLATE, 0.0f}, {CONE_FOOT, 0.5f * CONE_PLATE, CONE_FOOT});
    band(orange, 0.0f, 0.38f);
    band(white, 0.38f, 0.56f);
    band(orange, 0.56f, 0.72f);
    band(white, 0.72f, 0.84f);
    band(orange, 0.84f, 1.0f);
    orange.lid(CONE_HEIGHT, CONE_TIP);
    return {orange.take(), white.take()};
}

std::optional<Shape> raised(const std::optional<Shape>& shape, float height) {
    return shape.has_value() ? Shape::offset(*shape, {0.0f, height, 0.0f}) : std::nullopt;
}

}  // namespace

std::vector<ObstaclePiece> piecesOf(ObstacleKind kind) {
    switch (kind) {
        case ObstacleKind::WALL:
            return wall();
        case ObstacleKind::POST:
            return post();
        case ObstacleKind::RAMP:
            return ramp();
        case ObstacleKind::CRATE:
            return crate();
        case ObstacleKind::BARREL:
            return barrel();
        case ObstacleKind::CONE:
            return cone();
        case ObstacleKind::COUNT:
            break;
    }
    return {};
}

std::optional<Shape> collisionOf(ObstacleKind kind) {
    switch (kind) {
        case ObstacleKind::WALL:
            return raised(Shape::box(WALL), WALL.y);
        case ObstacleKind::POST:
            return raised(Shape::cylinder(0.5f * POST_HEIGHT, POST_RADIUS), 0.5f * POST_HEIGHT);
        case ObstacleKind::RAMP:
            return Shape::convexHull(rampCorners());
        case ObstacleKind::CRATE:
            return raised(Shape::box({CRATE, CRATE, CRATE}), CRATE);
        case ObstacleKind::BARREL:
            return raised(Shape::cylinder(0.5f * BARREL_HEIGHT, BARREL_RADIUS), 0.5f * BARREL_HEIGHT);
        case ObstacleKind::CONE: {
            std::vector<Vec3> corners;
            for (const float x : {-1.0f, 1.0f}) {
                for (const float z : {-1.0f, 1.0f}) {
                    corners.push_back({x * CONE_FOOT, 0.0f, z * CONE_FOOT});
                    corners.push_back({x * CONE_FOOT, CONE_PLATE, z * CONE_FOOT});
                    corners.push_back({x * CONE_TIP, CONE_HEIGHT, z * CONE_TIP});
                }
            }
            return Shape::convexHull(corners);
        }
        case ObstacleKind::COUNT:
            break;
    }
    return std::nullopt;
}

float weightOf(ObstacleKind kind) noexcept {
    switch (kind) {
        case ObstacleKind::CRATE:
            return 40.0f;
        case ObstacleKind::BARREL:
            return 18.0f;
        case ObstacleKind::CONE:
            return 3.0f;
        case ObstacleKind::WALL:
        case ObstacleKind::POST:
        case ObstacleKind::RAMP:
        case ObstacleKind::COUNT:
            break;
    }
    return 0.0f;
}

}  // namespace MakersDozen::Driving
