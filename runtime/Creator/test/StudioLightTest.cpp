#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "MakersDozen/Creator/StudioLight.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

TEST(StudioRadianceTest, HasBrightSoftboxesInADimRoom) {
    float least = 1.0e6f;
    float most = 0.0f;
    for (int row = 0; row < 32; ++row) {
        for (int column = 0; column < 64; ++column) {
            const float up = 1.0f - 2.0f * (static_cast<float>(row) + 0.5f) / 32.0f;
            const float around = static_cast<float>(column) * 0.0981748f;
            const float wide = std::sqrt(1.0f - up * up);
            const Vec3 light = studioRadiance({wide * std::sin(around), up, wide * std::cos(around)});
            ASSERT_GE(std::min({light.x, light.y, light.z}), 0.0f);
            least = std::min(least, light.y);
            most = std::max(most, light.y);
        }
    }

    EXPECT_GT(most, least * 10.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
