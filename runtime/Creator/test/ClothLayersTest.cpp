#include <gtest/gtest.h>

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

    layers.clear(cloth, sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_GE(point.y, 1.0f + CLEARANCE - 1.0e-4f);
    }
}

TEST(ClothLayersTest, LeavesClothThatLiesClear) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    SurfaceShape cloth = sheet(1.02f);

    layers.clear(cloth, sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_FLOAT_EQ(point.y, 1.02f);
    }
}

TEST(ClothLayersTest, LiftsClothOutOfTheTopmostLayer) {
    ClothLayers layers;
    layers.add(sheet(1.0f));
    layers.add(sheet(1.006f));
    SurfaceShape cloth = sheet(1.005f);

    layers.clear(cloth, sheetCorners(), CLEARANCE);

    for (const Vec3& point : cloth.m_positions) {
        EXPECT_GE(point.y, 1.006f + CLEARANCE - 1.0e-4f);
    }
}

TEST(ClothLayersTest, LeavesClothOverNothing) {
    SurfaceShape cloth = sheet(1.0f);

    ClothLayers{}.clear(cloth, sheetCorners(), CLEARANCE);

    EXPECT_FLOAT_EQ(cloth.m_positions.front().y, 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
