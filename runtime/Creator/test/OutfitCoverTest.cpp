#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "MakersDozen/Creator/OutfitCover.h"

namespace MakersDozen::Creator {
namespace {

constexpr std::size_t LENGTH = 40;

/// A long strip of skin, two points wide, whose points are numbered along it and then along its other side.
SurfaceRings strip() {
    std::vector<std::uint32_t> corners;
    for (std::uint32_t at = 0; at + 1 < LENGTH; ++at) {
        const std::uint32_t beside = at + LENGTH;
        corners.insert(corners.end(), {at, beside, at + 1, at + 1, beside, beside + 1});
    }
    return {2 * LENGTH, corners};
}

/// Cloth of the layer `layer` over the strip from `first` on.
OutfitCover::Cloth clothFrom(std::size_t first, ClothLayer layer, std::uint8_t openRings = 3) {
    OutfitCover::Cloth cloth{
        .m_under = std::vector<bool>(2 * LENGTH),
        .m_wear = {.m_layer = static_cast<std::uint8_t>(layer), .m_openRings = openRings}};
    for (std::size_t at = 0; at < 2 * LENGTH; ++at) {
        cloth.m_under[at] = at % LENGTH >= first;
    }
    return cloth;
}

TEST(OutfitCoverTest, DrawsClothFurtherBackTheDeeperItLiesUnderOthers) {
    const SurfaceRings rings = strip();
    const OutfitCover cover(rings, {clothFrom(0, ClothLayer::BOTTOM), clothFrom(10, ClothLayer::TOP)});

    const std::vector<float> behind = cover.behind(1, static_cast<int>(ClothLayer::BOTTOM));

    EXPECT_FLOAT_EQ(behind[2], 0.0f);
    EXPECT_GT(behind[25], behind[14]);
    EXPECT_GT(behind[25], 0.5f);
}

TEST(OutfitCoverTest, PutsLowerLayersBehindHigherOnes) {
    const SurfaceRings rings = strip();
    const OutfitCover cover(rings, {clothFrom(0, ClothLayer::SKIN), clothFrom(0, ClothLayer::OUTER)});

    const float bottom = cover.behind(1, static_cast<int>(ClothLayer::BOTTOM))[20];
    const float top = cover.behind(1, static_cast<int>(ClothLayer::TOP))[20];
    const float between = cover.behind(1, 35)[20];

    EXPECT_GT(bottom, between);
    EXPECT_GT(between, top);
    EXPECT_GT(top, 0.0f);
}

TEST(OutfitCoverTest, LeavesOutOnlyWhatLiesFarInsideOfTheEdges) {
    const SurfaceRings rings = strip();
    const OutfitCover cover(rings, {clothFrom(0, ClothLayer::BOTTOM), clothFrom(10, ClothLayer::TOP, 9)});

    const std::vector<bool> hidden = cover.hidden(1);

    EXPECT_FALSE(hidden[10]);
    EXPECT_FALSE(hidden[16]);
    EXPECT_TRUE(hidden[30]);
}

TEST(OutfitCoverTest, DrawsBareSkinInItsPlace) {
    const SurfaceRings rings = strip();
    const OutfitCover cover(rings, {clothFrom(20, ClothLayer::TOP)});

    const std::vector<float> behind = cover.skinBehind();

    EXPECT_FLOAT_EQ(behind[5], 0.0f);
    EXPECT_FLOAT_EQ(behind[30], OutfitCover::SKIN_BEHIND);
}

TEST(OutfitCoverTest, KeepsSkinBehindClothThatOthersPutFurtherBack) {
    const SurfaceRings rings = strip();
    const OutfitCover cover(rings, {clothFrom(0, ClothLayer::BOTTOM), clothFrom(0, ClothLayer::TOP)});

    EXPECT_GT(cover.skinBehind()[30], cover.behind(1, static_cast<int>(ClothLayer::BOTTOM))[30]);
}

}  // namespace
}  // namespace MakersDozen::Creator
