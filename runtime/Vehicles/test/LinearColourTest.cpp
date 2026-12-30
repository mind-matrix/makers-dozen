#include <gtest/gtest.h>

#include "MakersDozen/Vehicles/LinearColour.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

TEST(LinearColourTest, KeepsTheOrderOfItsParts) {
    EXPECT_EQ(linearColour(0x000000), Vec3{});
    EXPECT_NEAR(linearColour(0xFF0000).x, 1.0f, 1.0e-5f);
    EXPECT_EQ(linearColour(0xFF0000).y, 0.0f);
    EXPECT_NEAR(linearColour(0x00FF00).y, 1.0f, 1.0e-5f);
    EXPECT_NEAR(linearColour(0x0000FF).z, 1.0f, 1.0e-5f);
}

TEST(LinearColourTest, DecodesSrgb) {
    const Vec3 colour = linearColour(0x0A80BC);
    EXPECT_NEAR(colour.x, 0.003035f, 1.0e-5f);
    EXPECT_NEAR(colour.y, 0.215861f, 1.0e-4f);
    EXPECT_NEAR(colour.z, 0.502886f, 1.0e-4f);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
