#include <gtest/gtest.h>

#include <cstdint>
#include <numeric>
#include <vector>

#include "MakersDozen/Creator/TuckRoom.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::size_t LENGTH = 30;
/// Between two points along the strip, in metres.
constexpr float STEP = 0.01f;

std::vector<std::uint32_t> stripCorners() {
    std::vector<std::uint32_t> corners;
    for (std::uint32_t at = 0; at + 1 < LENGTH; ++at) {
        const std::uint32_t beside = at + LENGTH;
        corners.insert(corners.end(), {at, beside, at + 1, at + 1, beside, beside + 1});
    }
    return corners;
}

/// A long, flat strip, two points wide, at `height`. Its points are numbered along it, then along its other side.
SurfaceShape stripAt(float height) {
    SurfaceShape strip;
    for (std::size_t at = 0; at < 2 * LENGTH; ++at) {
        strip.m_positions.push_back({static_cast<float>(at % LENGTH) * STEP, height, at < LENGTH ? 0.0f : STEP});
        strip.m_normals.push_back({0.0f, 1.0f, 0.0f});
    }
    return strip;
}

/// A shaft over the first ten points of a leg that is stretched out flat, `height` metres from the skin.
TuckRoom underAShaft(float height) {
    const SurfaceRings rings(2 * LENGTH, stripCorners());
    std::vector<ClothLayers::Footing> shaft;
    for (std::size_t at = 0; at < 2 * LENGTH; ++at) {
        if (at % LENGTH < 10) {
            shaft.push_back({.m_height = height, .m_point = at});
        }
    }
    return {stripAt(0.0f), rings, shaft};
}

/// The points of the skin under a trouser leg that lies along the whole leg.
std::vector<std::size_t> allSkin() {
    std::vector<std::size_t> below(2 * LENGTH);
    std::iota(below.begin(), below.end(), std::size_t{0});
    return below;
}

TEST(TuckRoomTest, LeavesLessRoomInsideThanTheGarmentIsAway) {
    const TuckRoom room = underAShaft(0.01f);

    EXPECT_GT(room.most(4), 0.0f);
    EXPECT_LT(room.most(4), 0.01f);
}

TEST(TuckRoomTest, WidensBeyondTheEdge) {
    const TuckRoom room = underAShaft(0.01f);

    EXPECT_LT(room.most(8), room.most(12));
    EXPECT_LT(room.most(12), room.most(14));
    EXPECT_GT(room.most(LENGTH - 1), 0.05f);
}

TEST(TuckRoomTest, DrawsTrousersIntoTheShaft) {
    const TuckRoom room = underAShaft(0.01f);
    SurfaceShape leg = stripAt(0.03f);

    room.tuck(leg, stripCorners(), allSkin());

    EXPECT_LT(leg.m_positions[4].y, 0.01f);
    EXPECT_GT(leg.m_positions[4].y, 0.0f);
}

TEST(TuckRoomTest, LeavesClothFarFromTheShaftAlone) {
    const TuckRoom room = underAShaft(0.01f);
    SurfaceShape leg = stripAt(0.03f);

    room.tuck(leg, stripCorners(), allSkin());

    EXPECT_FLOAT_EQ(leg.m_positions[LENGTH - 1].y, 0.03f);
}

TEST(TuckRoomTest, LeavesClothAloneThatFits) {
    const TuckRoom room = underAShaft(0.01f);
    SurfaceShape leg = stripAt(0.002f);

    room.tuck(leg, stripCorners(), allSkin());

    EXPECT_FLOAT_EQ(leg.m_positions[4].y, 0.002f);
}

TEST(TuckRoomTest, LeavesClothAloneThatHasNoSkinUnderIt) {
    const TuckRoom room = underAShaft(0.01f);
    SurfaceShape leg = stripAt(0.03f);

    room.tuck(leg, stripCorners(), std::vector<std::size_t>(2 * LENGTH, TuckRoom::NO_SKIN));

    EXPECT_FLOAT_EQ(leg.m_positions[4].y, 0.03f);
}

}  // namespace
}  // namespace MakersDozen::Creator
