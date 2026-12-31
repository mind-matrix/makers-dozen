#include "ObstacleShape.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>

#include "Junk/Core/Quat.h"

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
constexpr Vec3 SPLINTERS{0.50f, 0.38f, 0.22f};
constexpr Vec3 DARK_TIMBER{0.24f, 0.14f, 0.06f};
constexpr Vec3 DARK_STEEL{0.06f, 0.065f, 0.07f};
constexpr Vec3 BRICK{0.27f, 0.10f, 0.06f};
constexpr Vec3 BLUE{0.03f, 0.11f, 0.32f};
constexpr Vec3 WET_CONCRETE{0.10f, 0.105f, 0.085f};
constexpr Vec3 PLANKS{0.30f, 0.25f, 0.19f};
constexpr Vec3 GRANITE{0.21f, 0.20f, 0.185f};
constexpr Vec3 WET_GRANITE{0.055f, 0.058f, 0.045f};
constexpr Vec3 CLADDING{0.50f, 0.52f, 0.53f};
constexpr Vec3 ROOFING{0.24f, 0.27f, 0.30f};
constexpr Vec3 DOORS{0.10f, 0.20f, 0.33f};
constexpr Vec3 WINDOWS{0.018f, 0.030f, 0.036f};
constexpr Vec3 SUNNY_LEAVES{0.085f, 0.130f, 0.035f};
constexpr Vec3 SHADY_LEAVES{0.040f, 0.070f, 0.022f};
constexpr Vec3 BARK{0.10f, 0.075f, 0.05f};

/// Half the measures of the obstacles.
constexpr Vec3 WALL{3.0f, 0.75f, 0.4f};
constexpr Vec3 HIGH_WALL{11.0f, 4.0f, 0.6f};
constexpr float POST_RADIUS = 0.11f;
constexpr float POST_HEIGHT = 2.6f;
constexpr float MAST_RADIUS = 0.20f;
constexpr float MAST_HEIGHT = 9.0f;
constexpr Vec3 RAMP{1.7f, 0.9f, 2.6f};
constexpr float CRATE = 0.45f;
constexpr float BARREL_RADIUS = 0.29f;
constexpr float BARREL_HEIGHT = 0.88f;
constexpr float CONE_HEIGHT = 0.72f;
constexpr float CONE_FOOT = 0.20f;
constexpr float CONE_TIP = 0.035f;
constexpr float CONE_PLATE = 0.03f;
/// Half the size of what people on foot get over.
constexpr Vec3 HURDLE{1.2f, 0.38f, 0.05f};
constexpr float HURDLE_BAR = 0.09f;
constexpr float HURDLE_FOOT = 0.28f;
constexpr Vec3 LOW_WALL{1.8f, 0.48f, 0.15f};
constexpr float COPING = 0.05f;
constexpr Vec3 PLATFORM{1.5f, 0.30f, 1.5f};
constexpr Vec3 LEDGE{2.0f, 0.85f, 1.6f};
constexpr int STEPS = 9;
constexpr float STEP_DEPTH = 0.29f;
constexpr float STAIRS_HALF_WIDTH = 0.9f;
constexpr Vec3 BENCH{0.5f * BENCH_WIDTH, 0.5f * BENCH_HEIGHT, 0.5f * BENCH_DEPTH};
constexpr float BENCH_SEAT = 0.03f;
/// The board of a target, half its thickness, how high its middle is, and half the length of the feet of its stand.
constexpr float TARGET_RADIUS = 0.45f;
constexpr float TARGET_THICKNESS = 0.035f;
constexpr float TARGET_HEIGHT = 1.30f;
constexpr float TARGET_FEET = 0.42f;
constexpr Vec3 TARGET_LEG{0.030f, 0.82f, 0.025f};
constexpr float TARGET_LEGS_APART = 0.24f;
constexpr int TARGET_RINGS = 5;
/// Half the measures of the top of a table and of its legs, and how high its top is.
constexpr Vec3 TABLE_TOP{0.75f, 0.022f, 0.32f};
constexpr float TABLE_LEG = 0.035f;
constexpr float TABLE_HEIGHT = 0.90f;
/// Brighter than any surface, as it glows.
constexpr Vec3 GLOW{12.0f, 5.5f, 1.2f};
constexpr float BUOY_RADIUS = 0.42f;
constexpr float BUOY_BODY = 1.07f;
constexpr float BUOY_HEIGHT = 1.35f;
constexpr float BUOY_STAFF = 0.05f;
/// How far a landing stage reaches down into the water, and how thick its deck is.
constexpr Vec3 JETTY{1.2f, PIER_HEIGHT, 6.0f};
constexpr float JETTY_DEPTH = 1.4f;
constexpr float JETTY_DECK = 0.16f;
/// How thick the planks of a pier are, up to where the block under them is wet, and how far it stands back from them.
constexpr float PIER_PLANK = 0.07f;
constexpr float PIER_WET = 0.16f;
constexpr float PIER_SET_BACK = 0.08f;
/// Half the width of the piles of a landing stage, how far they stick out above its deck, and where they are along it.
constexpr float PILE = 0.13f;
constexpr float PILE_HEIGHT = 0.45f;
constexpr std::array<float, 4> PILES{-5.6f, -1.9f, 1.9f, 5.6f};
/// Half the measures of a rock, and how deep under water its middle is.
constexpr Vec3 ROCK{1.7f, 1.35f, 1.3f};
constexpr float ROCK_DEPTH = 0.25f;
/// Half the measures of a quay, how high its kerb is, how far up the water keeps it dark, and its fenders: how thick
/// they are, half their width and where they are along it.
constexpr Vec3 QUAY{4.2f, 1.5f, 0.8f};
constexpr float QUAY_KERB = 0.22f;
constexpr float QUAY_WET = 0.24f;
constexpr float FENDER = 0.10f;
constexpr float FENDER_HALF_WIDTH = 0.11f;
constexpr std::array<float, 4> FENDERS{-3.3f, -1.1f, 1.1f, 3.3f};

/// Half the width and the depth of a hangar, how high its walls and its roof are, its doors, and how far they are
/// proud.
constexpr float HANGAR_WIDTH = 21.0f;
constexpr float HANGAR_DEPTH = 15.0f;
constexpr float HANGAR_WALL = 8.0f;
constexpr float HANGAR_ROOF = 12.5f;
constexpr int HANGAR_ARCH = 12;
constexpr float HANGAR_DOORS = 15.0f;
constexpr float HANGAR_DOOR_HEIGHT = 7.2f;
constexpr float HANGAR_PROUD = 0.10f;
/// How high the shaft, the room and the mast of a control tower reach, and how wide they are to each side.
constexpr float TOWER_SHAFT = 17.0f;
constexpr float TOWER_ROOM = 22.0f;
constexpr float TOWER_MAST = 27.0f;
constexpr float TOWER_SHAFT_RADIUS = 2.6f;
constexpr float TOWER_ROOM_RADIUS = 4.8f;
constexpr float TOWER_MAST_RADIUS = 0.10f;
/// The pole of a windsock, and its sleeve: where it begins and ends, and how wide it is.
constexpr float SOCK_POLE = 6.0f;
constexpr float SOCK_POLE_RADIUS = 0.07f;
constexpr float SOCK_LENGTH = 3.4f;
constexpr float SOCK_MOUTH = 0.45f;
constexpr float SOCK_END = 0.22f;
/// The radius of a ring to fly through and that of its tube, and how finely it is made.
constexpr float HOOP_RADIUS = 26.0f;
constexpr float HOOP_TUBE = 0.75f;
constexpr int HOOP_PIECES = 48;
constexpr int HOOP_SIDES = 16;
constexpr int HOOP_SECTIONS = 16;
/// Half the measures of the crown of a tree, how high its middle is, and its trunk.
constexpr Vec3 CROWN{3.1f, 3.6f, 3.0f};
constexpr float CROWN_HEIGHT = 5.6f;
constexpr float TRUNK_RADIUS = 0.28f;
constexpr float TRUNK_HEIGHT = 3.4f;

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
            square(corner(side, false), corner(side + 1, false), corner(side + 1, true), corner(side, true));
        }
        return *this;
    }

    /// The side of a round thing from `from` to `to`, `fromRadius` and `toRadius` wide there.
    PieceBuilder& tube(const Vec3& from, float fromRadius, const Vec3& to, float toRadius) {
        const Vec3 along = normalize(to - from);
        const Vec3 beside =
            normalize(cross(std::abs(along.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}, along));
        const Vec3 over = cross(along, beside);
        const float lean = (fromRadius - toRadius) / length(to - from);
        const auto corner = [&](int side, bool isFar) {
            const float angle = FULL_TURN * static_cast<float>(side) / static_cast<float>(SIDES);
            const Vec3 out = beside * std::cos(angle) + over * std::sin(angle);
            return ObstacleCorner{
                .m_position = (isFar ? to : from) + out * (isFar ? toRadius : fromRadius),
                .m_normal = normalize(out + along * lean)};
        };
        for (int side = 0; side < SIDES; ++side) {
            square(corner(side, false), corner(side + 1, false), corner(side + 1, true), corner(side, true));
        }
        return *this;
    }

    /// The end of a round thing at `middle`, seen from where `way` points.
    PieceBuilder& end(const Vec3& middle, const Vec3& way, float radius) {
        const Vec3 beside =
            normalize(cross(std::abs(way.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}, way));
        const Vec3 over = cross(way, beside);
        const auto corner = [&](int side) {
            const float angle = FULL_TURN * static_cast<float>(side) / static_cast<float>(SIDES);
            return middle + (beside * std::cos(angle) + over * std::sin(angle)) * radius;
        };
        for (int side = 0; side < SIDES; ++side) {
            face({middle, corner(side), corner(side + 1)});
        }
        return *this;
    }

    /// The flat ring around `middle` from the radius `inner` to `outer`, seen from where the z axis points.
    PieceBuilder& ring(const Vec3& middle, float inner, float outer) {
        const auto corner = [&](int side, float radius) {
            const float angle = FULL_TURN * static_cast<float>(side) / static_cast<float>(SIDES);
            return middle + Vec3{std::cos(angle) * radius, std::sin(angle) * radius, 0.0f};
        };
        for (int side = 0; side < SIDES; ++side) {
            face({corner(side, inner), corner(side, outer), corner(side + 1, outer), corner(side + 1, inner)});
        }
        return *this;
    }

    /// A face with corners anticlockwise from outside, each with a normal of its own.
    PieceBuilder& square(
        const ObstacleCorner& first,
        const ObstacleCorner& second,
        const ObstacleCorner& third,
        const ObstacleCorner& fourth) {
        for (const ObstacleCorner* const corner : {&first, &second, &third, &first, &third, &fourth}) {
            m_piece.m_corners.push_back(*corner);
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

/// A row of blocks along x, black and yellow in turn, `half` wide to each side, from the height `low` to `high`.
void addKerb(std::vector<ObstaclePiece>& pieces, const Vec3& half, float low, float high) {
    constexpr int BLOCKS = 12;
    const float block = 2.0f * half.x / static_cast<float>(BLOCKS);
    PieceBuilder yellow(YELLOW, 0.6f);
    PieceBuilder black(BLACK, 0.6f);
    for (int index = 0; index < BLOCKS; ++index) {
        const Vec3 middle{-half.x + (static_cast<float>(index) + 0.5f) * block, 0.5f * (low + high), 0.0f};
        (index % 2 == 0 ? yellow : black).box(middle, {0.5f * block, 0.5f * (high - low), half.z});
    }
    pieces.push_back(yellow.take());
    pieces.push_back(black.take());
}

std::vector<ObstaclePiece> quay() {
    const float face = QUAY.z - FENDER;
    const float kerb = QUAY.y - QUAY_KERB;
    std::vector<ObstaclePiece> pieces{
        PieceBuilder(WET_CONCRETE, 0.45f)
            .box({0.0f, 0.5f * (QUAY_WET - QUAY.y), 0.0f}, {QUAY.x, 0.5f * (QUAY_WET + QUAY.y), face})
            .take(),
        PieceBuilder(CONCRETE, 0.92f)
            .box({0.0f, 0.5f * (kerb + QUAY_WET), 0.0f}, {QUAY.x, 0.5f * (kerb - QUAY_WET), face})
            .take()};
    PieceBuilder rubber(BLACK, 0.75f);
    for (const float along : FENDERS) {
        for (const float side : {-1.0f, 1.0f}) {
            rubber.box(
                {along, 0.5f * (kerb - QUAY.y), side * (face + 0.5f * FENDER)},
                {FENDER_HALF_WIDTH, 0.5f * (kerb + QUAY.y), 0.5f * FENDER});
        }
    }
    pieces.push_back(rubber.take());
    addKerb(pieces, {QUAY.x, QUAY.y, QUAY.z}, kerb, QUAY.y);
    return pieces;
}

std::vector<ObstaclePiece> wall(const Vec3& half) {
    constexpr float KERB = 0.32f;
    const float below = half.y - 0.5f * KERB;
    std::vector<ObstaclePiece> pieces{
        PieceBuilder(CONCRETE, 0.92f).box({0.0f, below, 0.0f}, {half.x, below, half.z}).take()};
    addKerb(pieces, half, 2.0f * below, 2.0f * half.y);
    return pieces;
}

std::vector<ObstaclePiece> hurdle() {
    PieceBuilder white(WHITE, 0.5f);
    PieceBuilder red(RED, 0.5f);
    constexpr int BANDS = 7;
    const float band = 2.0f * HURDLE.x / static_cast<float>(BANDS);
    for (int index = 0; index < BANDS; ++index) {
        const float across = -HURDLE.x + (static_cast<float>(index) + 0.5f) * band;
        (index % 2 == 0 ? red : white)
            .box({across, 2.0f * HURDLE.y - HURDLE_BAR, 0.0f}, {0.5f * band, HURDLE_BAR, 0.4f * HURDLE.z});
    }
    PieceBuilder steel(DARK_STEEL, 0.4f);
    for (const float side : {-0.8f, 0.8f}) {
        const float out = side * HURDLE.x;
        const float leg = HURDLE.y - HURDLE_BAR;
        steel.box({out, leg, 0.0f}, {0.025f, leg, 0.025f});
        steel.box({out, 0.025f, 0.0f}, {0.03f, 0.025f, HURDLE_FOOT});
    }
    return {red.take(), white.take(), steel.take()};
}

/// A block of concrete `half` its size with a lighter slab on top that stands out a little.
std::vector<ObstaclePiece> coped(const Vec3& half, const Vec3& colour) {
    constexpr float OUT = 0.03f;
    const float below = half.y - 0.5f * COPING;
    return {
        PieceBuilder(colour, 0.92f).box({0.0f, below, 0.0f}, {half.x - OUT, below, half.z - OUT}).take(),
        PieceBuilder(CONCRETE, 0.85f)
            .box({0.0f, 2.0f * half.y - 0.5f * COPING, 0.0f}, {half.x, 0.5f * COPING, half.z})
            .take()};
}

std::vector<ObstaclePiece> platform() {
    constexpr int PLANKS_ACROSS = 10;
    constexpr float THICK = 0.025f;
    constexpr float SLIT = 0.004f;
    PieceBuilder planks(PLANKS, 0.85f);
    const float plank = 2.0f * PLATFORM.z / static_cast<float>(PLANKS_ACROSS);
    for (int index = 0; index < PLANKS_ACROSS; ++index) {
        const float along = -PLATFORM.z + (static_cast<float>(index) + 0.5f) * plank;
        planks.box({0.0f, 2.0f * PLATFORM.y - THICK, along}, {PLATFORM.x, THICK, 0.5f * plank - SLIT});
    }
    const float below = PLATFORM.y - THICK;
    return {
        PieceBuilder(DARK_TIMBER, 0.9f)
            .box({0.0f, below, 0.0f}, {PLATFORM.x - 0.03f, below, PLATFORM.z - 0.03f})
            .take(),
        planks.take()};
}

/// The middle of a step and half its size.
std::pair<Vec3, Vec3> stepOf(int step) {
    const float rise = 2.0f * LEDGE.y / static_cast<float>(STEPS);
    const float length = STEP_DEPTH * static_cast<float>(STEPS);
    const float front = -0.5f * length + STEP_DEPTH * static_cast<float>(step);
    const float half = 0.5f * rise * static_cast<float>(step + 1);
    return {{0.0f, half, front + 0.5f * STEP_DEPTH}, {STAIRS_HALF_WIDTH, half, 0.5f * STEP_DEPTH}};
}

std::vector<ObstaclePiece> stairs() {
    constexpr float NOSE = 0.02f;
    PieceBuilder blocks(CONCRETE, 0.9f);
    PieceBuilder edges(YELLOW, 0.7f);
    for (int step = 0; step < STEPS; ++step) {
        const auto [middle, half] = stepOf(step);
        blocks.box(middle, half);
        edges.box({0.0f, 2.0f * half.y, middle.z - half.z + NOSE}, {half.x, 0.004f, NOSE});
    }
    return {blocks.take(), edges.take()};
}

std::vector<ObstaclePiece> bench() {
    constexpr int SLATS = 4;
    PieceBuilder seat(TIMBER, 0.6f);
    PieceBuilder legs(DARK_STEEL, 0.45f);
    const float slat = 2.0f * BENCH.z / static_cast<float>(SLATS);
    for (int index = 0; index < SLATS; ++index) {
        const float along = -BENCH.z + (static_cast<float>(index) + 0.5f) * slat;
        seat.box({0.0f, 2.0f * BENCH.y - BENCH_SEAT, along}, {BENCH.x, BENCH_SEAT, 0.5f * slat - 0.006f});
    }
    const float under = BENCH.y - BENCH_SEAT;
    for (const float side : {-0.8f, 0.8f}) {
        legs.box({side * BENCH.x, under, 0.0f}, {0.03f, under, 0.8f * BENCH.z});
    }
    return {seat.take(), legs.take()};
}

std::vector<ObstaclePiece> target() {
    constexpr std::array<Vec3, TARGET_RINGS> PAINTS{YELLOW, RED, BLUE, BLACK, WHITE};
    const Vec3 front{0.0f, TARGET_HEIGHT, TARGET_THICKNESS};
    const Vec3 back{0.0f, TARGET_HEIGHT, -TARGET_THICKNESS};
    const float ring = TARGET_RADIUS / static_cast<float>(TARGET_RINGS);
    std::vector<ObstaclePiece> pieces;
    pieces.push_back(PieceBuilder(PAINTS[0], 0.7f).end(front, {0.0f, 0.0f, 1.0f}, ring).take());
    for (int index = 1; index < TARGET_RINGS; ++index) {
        const float inner = ring * static_cast<float>(index);
        pieces.push_back(
            PieceBuilder(PAINTS[static_cast<std::size_t>(index)], 0.7f).ring(front, inner, inner + ring).take());
    }
    pieces.push_back(PieceBuilder(TIMBER, 0.85f)
                         .tube(back, TARGET_RADIUS, front, TARGET_RADIUS)
                         .end(back, {0.0f, 0.0f, -1.0f}, TARGET_RADIUS)
                         .take());
    PieceBuilder stand(DARK_TIMBER, 0.8f);
    const float behind = -TARGET_THICKNESS - TARGET_LEG.z;
    for (const float side : {-TARGET_LEGS_APART, TARGET_LEGS_APART}) {
        stand.box({side, TARGET_LEG.y, behind}, TARGET_LEG);
        stand.box({side, TARGET_LEG.x, 0.0f}, {TARGET_LEG.x + 0.01f, TARGET_LEG.x, TARGET_FEET});
    }
    stand.box({0.0f, 0.4f, behind}, {TARGET_LEGS_APART, 0.03f, 0.02f});
    pieces.push_back(stand.take());
    return pieces;
}

/// Where the middles of the legs of a table are.
std::array<Vec3, 4> tableLegs() {
    const float out = TABLE_TOP.x - 2.0f * TABLE_LEG;
    const float ahead = TABLE_TOP.z - 2.0f * TABLE_LEG;
    const float middle = 0.5f * TABLE_HEIGHT - TABLE_TOP.y;
    return {{{out, middle, ahead}, {-out, middle, ahead}, {out, middle, -ahead}, {-out, middle, -ahead}}};
}

std::vector<ObstaclePiece> table() {
    constexpr int BOARDS = 4;
    std::array<PieceBuilder, 2> tops{PieceBuilder(TIMBER, 0.6f), PieceBuilder(TIMBER * 0.84f, 0.65f)};
    const float board = 2.0f * TABLE_TOP.z / static_cast<float>(BOARDS);
    for (int index = 0; index < BOARDS; ++index) {
        const float along = -TABLE_TOP.z + (static_cast<float>(index) + 0.5f) * board;
        tops[static_cast<std::size_t>(index % 2)].box(
            {0.0f, TABLE_HEIGHT - TABLE_TOP.y, along}, {TABLE_TOP.x, TABLE_TOP.y, 0.5f * board});
    }
    PieceBuilder frame(DARK_TIMBER, 0.75f);
    for (const Vec3& leg : tableLegs()) {
        frame.box(leg, {TABLE_LEG, leg.y, TABLE_LEG});
        frame.box({0.0f, TABLE_HEIGHT - 2.0f * TABLE_TOP.y - 0.04f, leg.z}, {std::abs(leg.x), 0.04f, 0.015f});
    }
    return {tops[0].take(), tops[1].take(), frame.take()};
}

std::vector<ObstaclePiece> hole() {
    constexpr float RADIUS = 0.013f;
    constexpr float TORN = 0.027f;
    return {
        PieceBuilder(BLACK, 0.95f).end({}, {0.0f, 0.0f, 1.0f}, RADIUS).take(),
        PieceBuilder(SPLINTERS, 0.95f).ring({}, RADIUS, TORN).take()};
}

std::vector<ObstaclePiece> cut() {
    constexpr float LONG = 0.17f;
    constexpr float WIDE = 0.006f;
    constexpr float TORN = 0.015f;
    PieceBuilder deep(BLACK, 0.95f);
    deep.face({{WIDE, 0.0f, 0.0f}, {0.0f, LONG, 0.0f}, {-WIDE, 0.0f, 0.0f}, {0.0f, -LONG, 0.0f}});
    PieceBuilder edges(SPLINTERS, 0.95f);
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 inner{side * WIDE, 0.0f, 0.0f};
        const Vec3 outer{side * TORN, 0.0f, 0.0f};
        edges.face({inner, outer, Vec3{0.0f, side * LONG, 0.0f}});
        edges.face({inner, Vec3{0.0f, -side * LONG, 0.0f}, outer});
    }
    return {deep.take(), edges.take()};
}

std::vector<ObstaclePiece> post(float height, float radius) {
    constexpr int BANDS = 6;
    PieceBuilder red(RED, 0.45f);
    PieceBuilder white(WHITE, 0.45f);
    for (int band = 0; band < BANDS; ++band) {
        const float low = height * static_cast<float>(band) / static_cast<float>(BANDS);
        const float high = height * static_cast<float>(band + 1) / static_cast<float>(BANDS);
        (band % 2 == 0 ? red : white).round(low, radius, high, radius);
    }
    white.lid(height, radius);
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

std::vector<ObstaclePiece> buoy() {
    constexpr float SHOULDER = 0.92f;
    PieceBuilder orange(ORANGE, 0.35f);
    PieceBuilder white(WHITE, 0.35f);
    PieceBuilder black(BLACK, 0.5f);
    orange.round(0.0f, 0.86f * BUOY_RADIUS, 0.12f, BUOY_RADIUS);
    orange.round(0.12f, BUOY_RADIUS, 0.46f, BUOY_RADIUS);
    white.round(0.46f, BUOY_RADIUS, 0.70f, BUOY_RADIUS);
    orange.round(0.70f, BUOY_RADIUS, SHOULDER, BUOY_RADIUS);
    orange.round(SHOULDER, BUOY_RADIUS, 1.02f, 0.80f * BUOY_RADIUS);
    orange.round(1.02f, 0.80f * BUOY_RADIUS, BUOY_BODY, 0.45f * BUOY_RADIUS);
    orange.lid(BUOY_BODY, 0.45f * BUOY_RADIUS);
    black.round(BUOY_BODY, BUOY_STAFF, BUOY_HEIGHT, 0.6f * BUOY_STAFF);
    black.lid(BUOY_HEIGHT, 0.6f * BUOY_STAFF);
    return {orange.take(), white.take(), black.take()};
}

constexpr float PILE_HALF_HEIGHT = 0.5f * (JETTY.y + PILE_HEIGHT + JETTY_DEPTH);

/// The middle of the pile of a landing stage at the side `side`.
Vec3 pileMiddle(float side, float along) {
    return {side * (JETTY.x + 0.5f * PILE), PILE_HALF_HEIGHT - JETTY_DEPTH, along};
}

std::vector<ObstaclePiece> jetty() {
    constexpr int PLANK_COUNT = 40;
    constexpr float GAP = 0.012f;
    PieceBuilder planks(PLANKS, 0.9f);
    PieceBuilder beams(DARK_TIMBER, 0.9f);
    const float plank = 2.0f * JETTY.z / static_cast<float>(PLANK_COUNT);
    const float thick = 0.25f * JETTY_DECK;
    for (int index = 0; index < PLANK_COUNT; ++index) {
        const float along = -JETTY.z + (static_cast<float>(index) + 0.5f) * plank;
        planks.box({0.0f, JETTY.y - thick, along}, {JETTY.x, thick, 0.5f * plank - GAP});
    }
    const float beam = 0.5f * JETTY_DECK - thick;
    for (const float side : {-1.0f, 1.0f}) {
        const float out = side * (JETTY.x - PILE);
        beams.box({out, JETTY.y - 2.0f * thick - beam, 0.0f}, {0.06f, beam, JETTY.z - GAP});
        for (const float along : PILES) {
            beams.box(pileMiddle(side, along), {PILE, PILE_HALF_HEIGHT, PILE});
        }
    }
    return {planks.take(), beams.take()};
}

std::vector<ObstaclePiece> pier() {
    constexpr int PLANK_COUNT = 40;
    constexpr float GAP = 0.010f;
    constexpr float HALF = 0.5f * PIER_WIDTH;
    constexpr float FACE = HALF - PIER_SET_BACK;
    constexpr float TOP = PIER_HEIGHT - PIER_PLANK;
    PieceBuilder planks(PLANKS, 0.9f);
    const float plank = PIER_WIDTH / static_cast<float>(PLANK_COUNT);
    for (int index = 0; index < PLANK_COUNT; ++index) {
        const float along = -HALF + (static_cast<float>(index) + 0.5f) * plank;
        planks.box({0.0f, TOP + 0.5f * PIER_PLANK, along}, {HALF, 0.5f * PIER_PLANK, 0.5f * (plank - GAP)});
    }
    return {
        planks.take(),
        PieceBuilder(WET_CONCRETE, 0.45f)
            .box({0.0f, 0.5f * (PIER_WET - JETTY_DEPTH), 0.0f}, {FACE, 0.5f * (PIER_WET + JETTY_DEPTH), FACE})
            .take(),
        PieceBuilder(CONCRETE, 0.92f)
            .box({0.0f, 0.5f * (TOP + PIER_WET), 0.0f}, {FACE, 0.5f * (TOP - PIER_WET), FACE})
            .take()};
}

/// The corners of a rock in rings from its top to its bottom.
constexpr int ROCK_RINGS = 9;
constexpr int ROCK_SIDES = 16;

Vec3 rockCorner(int ring, int side) {
    const float down = 0.5f * FULL_TURN * static_cast<float>(ring) / static_cast<float>(ROCK_RINGS - 1);
    const float around = FULL_TURN * static_cast<float>(side % ROCK_SIDES) / static_cast<float>(ROCK_SIDES);
    const Vec3 out{std::sin(down) * std::sin(around), std::cos(down), std::sin(down) * std::cos(around)};
    const float lumps = 0.12f * std::sin(2.3f * out.x + 4.1f * out.y + 1.0f) +
                        0.10f * std::sin(4.7f * out.z - 3.1f * out.x) + 0.05f * std::sin(9.0f * out.x + 7.0f * out.z);
    const Vec3 lumpy = out * (1.0f + lumps);
    return {ROCK.x * lumpy.x, ROCK.y * lumpy.y - ROCK_DEPTH, ROCK.z * lumpy.z};
}

std::vector<ObstaclePiece> rock() {
    constexpr float WET_BELOW = 0.16f;
    PieceBuilder dry(GRANITE, 0.92f);
    PieceBuilder wet(WET_GRANITE, 0.35f);
    for (int ring = 0; ring + 1 < ROCK_RINGS; ++ring) {
        for (int side = 0; side < ROCK_SIDES; ++side) {
            const Vec3 high = rockCorner(ring, side);
            const Vec3 highNext = rockCorner(ring, side + 1);
            const Vec3 low = rockCorner(ring + 1, side);
            const Vec3 lowNext = rockCorner(ring + 1, side + 1);
            PieceBuilder& piece = 0.25f * (high.y + highNext.y + low.y + lowNext.y) < WET_BELOW ? wet : dry;
            if (ring + 2 < ROCK_RINGS) {
                piece.face({high, low, lowNext});
            }
            if (ring > 0) {
                piece.face({high, lowNext, highNext});
            }
        }
    }
    return {dry.take(), wet.take()};
}

std::optional<Shape> rockShape() {
    std::vector<Vec3> corners;
    for (int ring = 0; ring < ROCK_RINGS; ++ring) {
        for (int side = 0; side < ROCK_SIDES; ++side) {
            corners.push_back(rockCorner(ring, side));
        }
    }
    return Shape::convexHull(corners);
}

std::optional<Shape> placed(const std::optional<Shape>& shape, const Vec3& middle) {
    return shape.has_value() ? Shape::offset(*shape, middle) : std::nullopt;
}

std::optional<Shape> raised(const std::optional<Shape>& shape, float height) {
    return placed(shape, {0.0f, height, 0.0f});
}

std::optional<Shape> joined(const std::vector<std::optional<Shape>>& shapes) {
    std::vector<Physics::ShapePart> parts;
    for (const std::optional<Shape>& shape : shapes) {
        if (!shape.has_value()) {
            return std::nullopt;
        }
        parts.push_back({.m_shape = *shape});
    }
    return Shape::compound(parts);
}

/// The outline of a hangar seen from its doors, from its left foot over its roof to its right one.
std::array<Vec3, HANGAR_ARCH + 3> hangarOutline() {
    std::array<Vec3, HANGAR_ARCH + 3> outline{};
    outline.front() = {HANGAR_WIDTH, 0.0f, 0.0f};
    outline.back() = {-HANGAR_WIDTH, 0.0f, 0.0f};
    for (int step = 0; step <= HANGAR_ARCH; ++step) {
        const float across = 1.0f - 2.0f * static_cast<float>(step) / static_cast<float>(HANGAR_ARCH);
        outline[static_cast<std::size_t>(step) + 1] = {
            across * HANGAR_WIDTH, HANGAR_WALL + (HANGAR_ROOF - HANGAR_WALL) * (1.0f - across * across), 0.0f};
    }
    return outline;
}

std::vector<ObstaclePiece> hangar() {
    constexpr int LEAVES = 6;
    constexpr float SEAM = 0.06f;
    const std::array<Vec3, HANGAR_ARCH + 3> outline = hangarOutline();
    const Vec3 front{0.0f, 0.0f, HANGAR_DEPTH - HANGAR_PROUD};
    const Vec3 rear{0.0f, 0.0f, -HANGAR_DEPTH};
    PieceBuilder walls(CLADDING, 0.55f);
    PieceBuilder roof(ROOFING, 0.50f);
    for (std::size_t index = 0; index + 1 < outline.size(); ++index) {
        const bool isWall = index == 0 || index + 2 == outline.size();
        (isWall ? walls : roof)
            .face(
                {outline[index] + front, outline[index] + rear, outline[index + 1] + rear, outline[index + 1] + front});
        if (!isWall) {
            walls.face({front, outline[index] + front, outline[index + 1] + front});
            walls.face({rear, outline[index + 1] + rear, outline[index] + rear});
        }
    }
    walls.face({front, outline.front() + front, outline[1] + front});
    walls.face({front, outline[outline.size() - 2] + front, outline.back() + front});
    walls.face({rear, outline[1] + rear, outline.front() + rear});
    walls.face({rear, outline.back() + rear, outline[outline.size() - 2] + rear});
    PieceBuilder doors(DOORS, 0.45f);
    PieceBuilder panes(WINDOWS, 0.12f);
    const float leaf = 2.0f * HANGAR_DOORS / static_cast<float>(LEAVES);
    for (int index = 0; index < LEAVES; ++index) {
        const float across = -HANGAR_DOORS + (static_cast<float>(index) + 0.5f) * leaf;
        const float half = 0.5f * HANGAR_PROUD;
        doors.box(
            {across, 0.5f * HANGAR_DOOR_HEIGHT, front.z + 0.5f * half},
            {0.5f * leaf - SEAM, 0.5f * HANGAR_DOOR_HEIGHT, 0.5f * half});
        panes.box(
            {across, 0.72f * HANGAR_DOOR_HEIGHT, front.z + half}, {0.34f * leaf, 0.09f * HANGAR_DOOR_HEIGHT, half});
    }
    return {walls.take(), roof.take(), doors.take(), panes.take()};
}

std::vector<ObstaclePiece> tower() {
    constexpr float FLOOR = 0.5f;
    constexpr float SILL = 1.1f;
    constexpr float ROOF = 0.55f;
    constexpr float NARROWER = 0.55f;
    PieceBuilder shaft(CLADDING, 0.7f);
    PieceBuilder trim(DOORS, 0.5f);
    PieceBuilder glass(WINDOWS, 0.08f);
    PieceBuilder mast(RED, 0.5f);
    const float room = TOWER_ROOM_RADIUS;
    shaft.round(0.0f, TOWER_SHAFT_RADIUS, TOWER_SHAFT - 1.2f, 0.85f * TOWER_SHAFT_RADIUS);
    shaft.round(TOWER_SHAFT - 1.2f, 0.85f * TOWER_SHAFT_RADIUS, TOWER_SHAFT, room - NARROWER);
    trim.round(TOWER_SHAFT, room - NARROWER, TOWER_SHAFT + FLOOR, room - NARROWER);
    shaft.round(TOWER_SHAFT + FLOOR, room - NARROWER, TOWER_SHAFT + FLOOR + SILL, room - 0.7f * NARROWER);
    glass.round(TOWER_SHAFT + FLOOR + SILL, room - 0.7f * NARROWER, TOWER_ROOM - ROOF, room);
    trim.round(TOWER_ROOM - ROOF, room, TOWER_ROOM, room - 0.2f).lid(TOWER_ROOM, room - 0.2f);
    mast.round(TOWER_ROOM, TOWER_MAST_RADIUS, TOWER_MAST, TOWER_MAST_RADIUS).lid(TOWER_MAST, TOWER_MAST_RADIUS);
    return {shaft.take(), trim.take(), glass.take(), mast.take()};
}

std::vector<ObstaclePiece> windsock() {
    constexpr int BANDS = 5;
    const float height = SOCK_POLE - SOCK_MOUTH;
    const auto at = [&](float share) { return Vec3{0.0f, height, SOCK_POLE_RADIUS + SOCK_LENGTH * share}; };
    const auto radiusAt = [](float share) { return SOCK_MOUTH + (SOCK_END - SOCK_MOUTH) * share; };
    PieceBuilder orange(ORANGE, 0.8f);
    PieceBuilder white(WHITE, 0.8f);
    PieceBuilder dark(BLACK, 0.9f);
    PieceBuilder pole(CLADDING, 0.45f);
    for (int band = 0; band < BANDS; ++band) {
        const float from = static_cast<float>(band) / static_cast<float>(BANDS);
        const float to = static_cast<float>(band + 1) / static_cast<float>(BANDS);
        (band % 2 == 0 ? orange : white).tube(at(from), radiusAt(from), at(to), radiusAt(to));
    }
    dark.end(at(0.0f), {0.0f, 0.0f, -1.0f}, SOCK_MOUTH).end(at(1.0f), {0.0f, 0.0f, 1.0f}, SOCK_END);
    pole.round(0.0f, SOCK_POLE_RADIUS, SOCK_POLE, SOCK_POLE_RADIUS).lid(SOCK_POLE, SOCK_POLE_RADIUS);
    return {orange.take(), white.take(), dark.take(), pole.take()};
}

/// The middle of the tube of a ring to fly through, the share `share` of the way around it.
Vec3 hoopMiddle(float share) {
    const float angle = FULL_TURN * share;
    return {HOOP_RADIUS * std::sin(angle), HOOP_RADIUS * std::cos(angle) + HOOP_RADIUS + HOOP_TUBE, 0.0f};
}

/// The corner of that tube the share `side` of the way around it.
ObstacleCorner hoopCorner(float share, float side) {
    const float angle = FULL_TURN * share;
    const Vec3 out{std::sin(angle), std::cos(angle), 0.0f};
    const Vec3 normal = out * std::cos(FULL_TURN * side) + Vec3{0.0f, 0.0f, std::sin(FULL_TURN * side)};
    return {.m_position = hoopMiddle(share) + normal * HOOP_TUBE, .m_normal = normal};
}

std::vector<ObstaclePiece> hoop() {
    constexpr int STRIPE = 3;
    PieceBuilder red(RED, 0.5f);
    PieceBuilder white(WHITE, 0.5f);
    for (int piece = 0; piece < HOOP_PIECES; ++piece) {
        const float from = static_cast<float>(piece) / static_cast<float>(HOOP_PIECES);
        const float to = static_cast<float>(piece + 1) / static_cast<float>(HOOP_PIECES);
        for (int side = 0; side < HOOP_SIDES; ++side) {
            const float low = static_cast<float>(side) / static_cast<float>(HOOP_SIDES);
            const float high = static_cast<float>(side + 1) / static_cast<float>(HOOP_SIDES);
            (piece / STRIPE % 2 == 0 ? red : white)
                .square(hoopCorner(from, low), hoopCorner(from, high), hoopCorner(to, high), hoopCorner(to, low));
        }
    }
    return {red.take(), white.take()};
}

std::optional<Shape> hoopShape() {
    std::vector<std::optional<Shape>> sections;
    for (int section = 0; section < HOOP_SECTIONS; ++section) {
        std::vector<Vec3> corners;
        for (int end = 0; end <= HOOP_PIECES / HOOP_SECTIONS; ++end) {
            const float share =
                static_cast<float>(section * HOOP_PIECES / HOOP_SECTIONS + end) / static_cast<float>(HOOP_PIECES);
            for (int side = 0; side < HOOP_SIDES; side += 2) {
                corners.push_back(
                    hoopCorner(share, static_cast<float>(side) / static_cast<float>(HOOP_SIDES)).m_position);
            }
        }
        sections.push_back(Shape::convexHull(corners));
    }
    return joined(sections);
}

/// The corners of the crown of a tree in rings from its top to its bottom.
constexpr int CROWN_RINGS = 9;
constexpr int CROWN_SIDES = 14;

Vec3 crownCorner(int ring, int side) {
    const float down = 0.5f * FULL_TURN * static_cast<float>(ring) / static_cast<float>(CROWN_RINGS - 1);
    const float around = FULL_TURN * static_cast<float>(side % CROWN_SIDES) / static_cast<float>(CROWN_SIDES);
    const Vec3 out{std::sin(down) * std::sin(around), std::cos(down), std::sin(down) * std::cos(around)};
    const float lumps = 0.10f * std::sin(5.1f * out.x + 3.7f * out.y + 0.6f) +
                        0.09f * std::sin(6.3f * out.z - 4.9f * out.y) +
                        0.07f * std::sin(11.0f * out.x - 9.0f * out.z + 2.0f);
    const Vec3 lumpy = out * (1.0f + lumps);
    return {CROWN.x * lumpy.x, CROWN.y * lumpy.y + CROWN_HEIGHT, CROWN.z * lumpy.z};
}

std::vector<ObstaclePiece> tree() {
    PieceBuilder sunny(SUNNY_LEAVES, 0.95f);
    PieceBuilder shady(SHADY_LEAVES, 0.95f);
    PieceBuilder bark(BARK, 0.95f);
    for (int ring = 0; ring + 1 < CROWN_RINGS; ++ring) {
        for (int side = 0; side < CROWN_SIDES; ++side) {
            const Vec3 high = crownCorner(ring, side);
            const Vec3 highNext = crownCorner(ring, side + 1);
            const Vec3 low = crownCorner(ring + 1, side);
            const Vec3 lowNext = crownCorner(ring + 1, side + 1);
            PieceBuilder& leaves = (3 * ring + 5 * side) % 7 < 7 - ring ? sunny : shady;
            if (ring + 2 < CROWN_RINGS) {
                leaves.face({high, low, lowNext});
            }
            if (ring > 0) {
                leaves.face({high, lowNext, highNext});
            }
        }
    }
    bark.round(0.0f, TRUNK_RADIUS, TRUNK_HEIGHT, 0.7f * TRUNK_RADIUS);
    return {sunny.take(), shady.take(), bark.take()};
}

std::optional<Shape> crownShape() {
    std::vector<Vec3> corners;
    for (int ring = 0; ring < CROWN_RINGS; ++ring) {
        for (int side = 0; side < CROWN_SIDES; ++side) {
            corners.push_back(crownCorner(ring, side));
        }
    }
    return Shape::convexHull(corners);
}

std::optional<Shape> hangarShape() {
    std::vector<Vec3> corners;
    for (const Vec3& corner : hangarOutline()) {
        corners.push_back(corner + Vec3{0.0f, 0.0f, HANGAR_DEPTH});
        corners.push_back(corner - Vec3{0.0f, 0.0f, HANGAR_DEPTH});
    }
    return Shape::convexHull(corners);
}

}  // namespace

std::vector<ObstaclePiece> piecesOf(ObstacleKind kind) {
    switch (kind) {
        case ObstacleKind::WALL:
            return wall(WALL);
        case ObstacleKind::POST:
            return post(POST_HEIGHT, POST_RADIUS);
        case ObstacleKind::HIGH_WALL:
            return wall(HIGH_WALL);
        case ObstacleKind::MAST:
            return post(MAST_HEIGHT, MAST_RADIUS);
        case ObstacleKind::RAMP:
            return ramp();
        case ObstacleKind::CRATE:
            return crate();
        case ObstacleKind::BARREL:
            return barrel();
        case ObstacleKind::CONE:
            return cone();
        case ObstacleKind::BUOY:
            return buoy();
        case ObstacleKind::JETTY:
            return jetty();
        case ObstacleKind::PIER:
            return pier();
        case ObstacleKind::ROCK:
            return rock();
        case ObstacleKind::QUAY:
            return quay();
        case ObstacleKind::HANGAR:
            return hangar();
        case ObstacleKind::TOWER:
            return tower();
        case ObstacleKind::WINDSOCK:
            return windsock();
        case ObstacleKind::HOOP:
            return hoop();
        case ObstacleKind::TREE:
            return tree();
        case ObstacleKind::HURDLE:
            return hurdle();
        case ObstacleKind::LOW_WALL:
            return coped(LOW_WALL, BRICK);
        case ObstacleKind::PLATFORM:
            return platform();
        case ObstacleKind::LEDGE:
            return coped(LEDGE, GRANITE);
        case ObstacleKind::STAIRS:
            return stairs();
        case ObstacleKind::BENCH:
            return bench();
        case ObstacleKind::TARGET:
            return target();
        case ObstacleKind::TABLE:
            return table();
        case ObstacleKind::COUNT:
            break;
    }
    return {};
}

std::vector<ObstaclePiece> piecesOf(MarkKind kind) {
    return kind == MarkKind::CUT ? cut() : hole();
}

std::vector<ObstaclePiece> flashPieces() {
    constexpr int SPIKES = 7;
    constexpr float WIDE = 0.018f;
    PieceBuilder flash(GLOW, 1.0f);
    const auto spike = [&](const Vec3& tip, const Vec3& across) {
        flash.face({across * WIDE, tip, across * -WIDE});
        flash.face({across * -WIDE, tip, across * WIDE});
    };
    for (int index = 0; index < SPIKES; ++index) {
        const float angle = FULL_TURN * static_cast<float>(index) / static_cast<float>(SPIKES);
        const Vec3 out{std::cos(angle), std::sin(angle), 0.0f};
        const Vec3 across{-out.y, out.x, 0.0f};
        spike(out * (index % 2 == 0 ? 0.10f : 0.07f) + Vec3{0.0f, 0.0f, 0.05f}, across);
        spike(out * 0.03f + Vec3{0.0f, 0.0f, index % 2 == 0 ? 0.24f : 0.17f}, across);
    }
    return {flash.take()};
}

std::vector<ObstaclePiece> tracePieces() {
    constexpr float WIDE = 0.006f;
    return {PieceBuilder(GLOW, 1.0f).box({0.0f, 0.0f, 0.5f}, {WIDE, WIDE, 0.5f}).take()};
}

int targetPoints(const Vec3& place) noexcept {
    const float out = std::hypot(place.x, place.y - TARGET_HEIGHT) / TARGET_RADIUS;
    const bool isInFront = place.z > 0.5f * TARGET_THICKNESS && place.z < 2.0f * TARGET_THICKNESS;
    return isInFront && out < 1.0f ? 2 * (TARGET_RINGS - static_cast<int>(out * static_cast<float>(TARGET_RINGS))) : 0;
}

std::optional<Shape> collisionOf(ObstacleKind kind) {
    switch (kind) {
        case ObstacleKind::WALL:
            return raised(Shape::box(WALL), WALL.y);
        case ObstacleKind::POST:
            return raised(Shape::cylinder(0.5f * POST_HEIGHT, POST_RADIUS), 0.5f * POST_HEIGHT);
        case ObstacleKind::HIGH_WALL:
            return raised(Shape::box(HIGH_WALL), HIGH_WALL.y);
        case ObstacleKind::MAST:
            return raised(Shape::cylinder(0.5f * MAST_HEIGHT, MAST_RADIUS), 0.5f * MAST_HEIGHT);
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
        case ObstacleKind::BUOY:
            return joined(
                {raised(Shape::cylinder(0.5f * BUOY_BODY, BUOY_RADIUS), 0.5f * BUOY_BODY),
                 raised(Shape::cylinder(0.5f * BUOY_HEIGHT, BUOY_STAFF), 0.5f * BUOY_HEIGHT)});
        case ObstacleKind::JETTY: {
            const float half = 0.5f * (JETTY.y + JETTY_DEPTH);
            std::vector<std::optional<Shape>> parts{raised(Shape::box({JETTY.x, half, JETTY.z}), JETTY.y - half)};
            for (const float side : {-1.0f, 1.0f}) {
                for (const float along : PILES) {
                    parts.push_back(placed(Shape::box({PILE, PILE_HALF_HEIGHT, PILE}), pileMiddle(side, along)));
                }
            }
            return joined(parts);
        }
        case ObstacleKind::PIER: {
            const float half = 0.5f * (PIER_HEIGHT + JETTY_DEPTH);
            return raised(Shape::box({0.5f * PIER_WIDTH, half, 0.5f * PIER_WIDTH}), PIER_HEIGHT - half);
        }
        case ObstacleKind::ROCK:
            return rockShape();
        case ObstacleKind::QUAY:
            return Shape::box(QUAY);
        case ObstacleKind::HANGAR:
            return hangarShape();
        case ObstacleKind::TOWER: {
            const float room = 0.5f * (TOWER_ROOM - TOWER_SHAFT);
            return joined(
                {raised(Shape::cylinder(0.5f * TOWER_SHAFT, TOWER_SHAFT_RADIUS), 0.5f * TOWER_SHAFT),
                 raised(Shape::cylinder(room, TOWER_ROOM_RADIUS), TOWER_SHAFT + room),
                 raised(Shape::cylinder(0.5f * TOWER_MAST, TOWER_MAST_RADIUS), 0.5f * TOWER_MAST)});
        }
        case ObstacleKind::WINDSOCK: {
            const Vec3 sleeve{SOCK_MOUTH, SOCK_MOUTH, 0.5f * SOCK_LENGTH};
            return joined(
                {raised(Shape::cylinder(0.5f * SOCK_POLE, SOCK_POLE_RADIUS), 0.5f * SOCK_POLE),
                 placed(Shape::box(sleeve), {0.0f, SOCK_POLE - SOCK_MOUTH, SOCK_POLE_RADIUS + sleeve.z})});
        }
        case ObstacleKind::HOOP:
            return hoopShape();
        case ObstacleKind::TREE:
            return joined(
                {raised(Shape::cylinder(0.5f * TRUNK_HEIGHT, TRUNK_RADIUS), 0.5f * TRUNK_HEIGHT), crownShape()});
        case ObstacleKind::HURDLE: {
            std::vector<std::optional<Shape>> parts{
                placed(Shape::box({HURDLE.x, HURDLE_BAR, HURDLE.z}), {0.0f, 2.0f * HURDLE.y - HURDLE_BAR, 0.0f})};
            for (const float side : {-0.8f, 0.8f}) {
                const float leg = HURDLE.y - HURDLE_BAR;
                parts.push_back(placed(Shape::box({0.05f, leg, 0.05f}), {side * HURDLE.x, leg, 0.0f}));
                parts.push_back(placed(Shape::box({0.05f, 0.05f, HURDLE_FOOT}), {side * HURDLE.x, 0.05f, 0.0f}));
            }
            return joined(parts);
        }
        case ObstacleKind::LOW_WALL:
            return raised(Shape::box(LOW_WALL), LOW_WALL.y);
        case ObstacleKind::PLATFORM:
            return raised(Shape::box(PLATFORM), PLATFORM.y);
        case ObstacleKind::LEDGE:
            return raised(Shape::box(LEDGE), LEDGE.y);
        case ObstacleKind::STAIRS: {
            std::vector<std::optional<Shape>> steps;
            for (int step = 0; step < STEPS; ++step) {
                const auto [middle, half] = stepOf(step);
                steps.push_back(placed(Shape::box(half), middle));
            }
            return joined(steps);
        }
        case ObstacleKind::BENCH:
            return raised(Shape::box(BENCH), BENCH.y);
        case ObstacleKind::TARGET: {
            const float behind = -TARGET_THICKNESS - TARGET_LEG.z;
            const std::optional<Shape> board = Shape::cylinder(TARGET_THICKNESS, TARGET_RADIUS);
            if (!board.has_value()) {
                return std::nullopt;
            }
            std::vector<std::optional<Shape>> parts{Shape::offset(
                *board,
                {0.0f, TARGET_HEIGHT, 0.0f},
                Junk::Core::Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.25f * FULL_TURN))};
            for (const float side : {-TARGET_LEGS_APART, TARGET_LEGS_APART}) {
                parts.push_back(placed(Shape::box(TARGET_LEG), {side, TARGET_LEG.y, behind}));
                parts.push_back(
                    placed(Shape::box({TARGET_LEG.x + 0.01f, TARGET_LEG.x, TARGET_FEET}), {side, TARGET_LEG.x, 0.0f}));
            }
            return joined(parts);
        }
        case ObstacleKind::TABLE: {
            std::vector<std::optional<Shape>> parts{
                placed(Shape::box(TABLE_TOP), {0.0f, TABLE_HEIGHT - TABLE_TOP.y, 0.0f})};
            for (const Vec3& leg : tableLegs()) {
                parts.push_back(placed(Shape::box({TABLE_LEG, leg.y, TABLE_LEG}), leg));
            }
            return joined(parts);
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
        case ObstacleKind::BUOY:
            return 32.0f;
        case ObstacleKind::TARGET:
            return 24.0f;
        case ObstacleKind::WALL:
        case ObstacleKind::POST:
        case ObstacleKind::HIGH_WALL:
        case ObstacleKind::MAST:
        case ObstacleKind::RAMP:
        case ObstacleKind::JETTY:
        case ObstacleKind::ROCK:
        case ObstacleKind::QUAY:
        case ObstacleKind::HANGAR:
        case ObstacleKind::TOWER:
        case ObstacleKind::WINDSOCK:
        case ObstacleKind::HOOP:
        case ObstacleKind::TREE:
        case ObstacleKind::HURDLE:
        case ObstacleKind::LOW_WALL:
        case ObstacleKind::PLATFORM:
        case ObstacleKind::LEDGE:
        case ObstacleKind::STAIRS:
        case ObstacleKind::BENCH:
        case ObstacleKind::TABLE:
        case ObstacleKind::PIER:
        case ObstacleKind::COUNT:
            break;
    }
    return 0.0f;
}

float draughtOf(ObstacleKind kind) noexcept {
    switch (kind) {
        case ObstacleKind::CRATE:
            return 0.45f;
        case ObstacleKind::BARREL:
            return 0.40f;
        case ObstacleKind::BUOY:
            return 0.22f;
        default:
            return 0.30f;
    }
}

}  // namespace MakersDozen::Driving
