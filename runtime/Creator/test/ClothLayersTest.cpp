#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "MakersDozen/Creator/ClothLayers.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr int SIDE = 21;
constexpr float SPACING = 0.01f;
constexpr float CLEARANCE = 0.004f;

/// A level sheet of points `height` above the ground, facing up.
[[nodiscard]] SurfaceShape sheet(float height) {
    SurfaceShape shape;
    for (int row = 0; row < SIDE; ++row) {
        for (int column = 0; column < SIDE; ++column) {
            shape.m_positions.push_back(
                {static_cast<float>(column) * SPACING, height, static_cast<float>(row) * SPACING});
            shape.m_normals.push_back({0.0f, 1.0f, 0.0f});
        }
    }
    return shape;
}

[[nodiscard]] std::vector<std::uint32_t> sheetCorners() {
    std::vector<std::uint32_t> corners;
    for (std::uint32_t row = 0; row + 1 < SIDE; ++row) {
        for (std::uint32_t column = 0; column + 1 < SIDE; ++column) {
            const std::uint32_t at = row * SIDE + column;
            corners.insert(corners.end(), {at, at + SIDE, at + 1, at + 1, at + SIDE, at + SIDE + 1});
        }
    }
    return corners;
}

TEST(ClothLayersTest, LiftsClothOutOfTheSkin) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    SurfaceShape cloth = sheet(0.995f);

    layers.clear(cloth, std::vector(cloth.m_normals), sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_GE(point.y, 1.0f + CLEARANCE - 1.0e-4f);
    }
}

TEST(ClothLayersTest, LeavesClothThatLiesClear) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    SurfaceShape cloth = sheet(1.02f);

    layers.clear(cloth, std::vector(cloth.m_normals), sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_FLOAT_EQ(point.y, 1.02f);
    }
}

TEST(ClothLayersTest, LiftsClothOutOfTheTopmostLayer) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    layers.add(sheet(1.006f));
    SurfaceShape cloth = sheet(1.005f);

    layers.clear(cloth, std::vector(cloth.m_normals), sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_GE(point.y, 1.006f + CLEARANCE - 1.0e-4f);
    }
}

TEST(ClothLayersTest, TellsHowFarTheClothIsOutside) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    SurfaceShape low = sheet(0.995f);
    SurfaceShape high = sheet(1.02f);
    SurfaceShape far = sheet(1.5f);

    EXPECT_NEAR(
        layers.clear(low, std::vector(low.m_normals), sheetCorners(), CLEARANCE).front().m_height, CLEARANCE, 1.0e-5f);
    EXPECT_NEAR(
        layers.clear(high, std::vector(high.m_normals), sheetCorners(), CLEARANCE).front().m_height, 0.02f, 1.0e-5f);
    EXPECT_FLOAT_EQ(
        layers.clear(far, std::vector(far.m_normals), sheetCorners(), CLEARANCE).front().m_height, ClothLayers::NEAR);
}

TEST(ClothLayersTest, TellsWhatTheClothLiesOver) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    layers.add(sheet(1.006f));
    SurfaceShape cloth = sheet(1.02f);
    SurfaceShape far = sheet(1.5f);

    EXPECT_EQ(layers.clear(cloth, std::vector(cloth.m_normals), sheetCorners(), CLEARANCE)[7].m_point, SIDE * SIDE + 7);
    EXPECT_EQ(layers.clear(far, std::vector(far.m_normals), sheetCorners(), CLEARANCE)[7].m_point, std::nullopt);
}

TEST(ClothLayersTest, TellsWhatASinglePointLiesOver) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    const Vec3 up{0.0f, 1.0f, 0.0f};

    const ClothLayers::Footing over = layers.footing({3.0f * SPACING, 1.007f, 2.0f * SPACING}, up);
    const ClothLayers::Footing far = layers.footing({0.0f, 1.5f, 0.0f}, up);

    EXPECT_NEAR(over.m_height, 0.007f, 1.0e-5f);
    EXPECT_EQ(over.m_point, 2 * SIDE + 3);
    EXPECT_EQ(far.m_point, std::nullopt);
}

TEST(ClothLayersTest, KeepsTheInsideOfClothOnTheSideItLiesOn) {
    constexpr float THICKNESS = 0.02f;
    ClothLayers layers;
    layers.add(sheet(1.0f));
    SurfaceShape underside = sheet(1.0f - THICKNESS);
    std::ranges::fill(underside.m_normals, Vec3{0.0f, -1.0f, 0.0f});
    layers.add(underside);
    SurfaceShape lining = sheet(1.0f + CLEARANCE * 2.0f);
    std::ranges::fill(lining.m_normals, Vec3{0.0f, -1.0f, 0.0f});
    const std::vector<Vec3> facing(lining.m_normals.size(), Vec3{0.0f, 1.0f, 0.0f});

    layers.clear(lining, facing, sheetCorners(), CLEARANCE);

    EXPECT_FLOAT_EQ(lining.m_positions.front().y, 1.0f + CLEARANCE * 2.0f);
}

TEST(ClothLayersTest, LeavesClothOverNothing) {
    SurfaceShape cloth = sheet(1.0f);

    ClothLayers{}.clear(cloth, std::vector(cloth.m_normals), sheetCorners(), CLEARANCE);

    EXPECT_FLOAT_EQ(cloth.m_positions.front().y, 1.0f);
}

TEST(ClothLayersTest, MeasuresTheFrontOfALimb) {
    constexpr int RINGS = 40;
    constexpr int CORNERS = 32;
    SurfaceShape leg;
    for (int ring = 0; ring <= RINGS; ++ring) {
        const float share = static_cast<float>(ring) / RINGS;
        for (int corner = 0; corner < CORNERS; ++corner) {
            const float angle = 6.2831853f * static_cast<float>(corner) / CORNERS;
            const Vec3 outward{std::sin(angle), 0.0f, std::cos(angle)};
            leg.m_positions.push_back(Vec3{0.1f, 0.9f - 0.4f * share, 0.0f} + outward * (0.10f - 0.04f * share));
            leg.m_normals.push_back(outward);
        }
    }
    ClothLayers layers;
    layers.add(leg);

    const ClothLimb limb = layers.limb({0.1f, 0.9f, 0.0f}, {0.1f, 0.5f, 0.0f});

    EXPECT_NEAR(limb.m_fromRadius, 0.105f, 0.006f);
    EXPECT_NEAR(limb.m_toRadius, 0.065f, 0.006f);
}

}  // namespace
}  // namespace MakersDozen::Creator
