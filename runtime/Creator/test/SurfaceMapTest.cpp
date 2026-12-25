#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/SurfaceMap.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr std::uint32_t TEXELS = 512;

[[nodiscard]] Vec3 texelAt(const ColourImage& map, const Vec2& uv) {
    const auto column = std::min(static_cast<std::uint32_t>(uv.x * TEXELS), TEXELS - 1);
    const auto row = std::min(static_cast<std::uint32_t>(uv.y * TEXELS), TEXELS - 1);
    const std::uint8_t* const texel = &map.m_texels[(std::size_t{row} * TEXELS + column) * 4];
    return Vec3{static_cast<float>(texel[0]), static_cast<float>(texel[1]), static_cast<float>(texel[2])} *
           (1.0f / 255.0f);
}

TEST(SurfaceMapTest, ShowsTheValuesOfPointsWhereTheTextureHasThem) {
    const RefinedSurface& surface = Testing::bodySpace().surface();
    const BodyShape body = Testing::bodySpace().shape({});
    std::vector<Vec3> values;
    for (const Vec3& point : body.m_surface.m_positions) {
        values.push_back({point.y / body.m_height, 0.25f, 1.0f});
    }

    const ColourImage map = surfaceMap(surface, surface.uvs(), values, TEXELS);

    ASSERT_EQ(map.m_texels.size(), std::size_t{TEXELS} * TEXELS * 4);
    std::size_t wrong = 0;
    for (std::size_t vertex = 0; vertex < surface.sources().size(); ++vertex) {
        const Vec3 texel = texelAt(map, surface.uvs()[vertex]);
        wrong += std::abs(texel.x - values[surface.sources()[vertex]].x) > 0.03f ? 1 : 0;
        EXPECT_NEAR(texel.y, 0.25f, 0.005f);
        EXPECT_NEAR(texel.z, 1.0f, 0.005f);
    }
    EXPECT_LT(static_cast<float>(wrong), 0.01f * static_cast<float>(surface.sources().size()));
}

TEST(SurfaceMapTest, KeepsValuesWithinTheRangeOfAPicture) {
    const RefinedSurface& surface = Testing::bodySpace().surface();
    const std::vector<Vec3> values(surface.surfaceSize(), {-3.0f, 7.0f, 0.5f});

    const Vec3 texel = texelAt(surfaceMap(surface, surface.uvs(), values, TEXELS), surface.uvs().front());

    EXPECT_FLOAT_EQ(texel.x, 0.0f);
    EXPECT_FLOAT_EQ(texel.y, 1.0f);
    EXPECT_NEAR(texel.z, 0.5f, 0.005f);
}

}  // namespace
}  // namespace MakersDozen::Creator
