#include <gtest/gtest.h>

#include <memory>

#include "MakersDozen/Creator/HairSmoothing.h"

namespace MakersDozen::Creator {
namespace {

TEST(HairSmoothingTest, NamesItselfAndItsShader) {
    const std::unique_ptr<HairSmoothing> smoothing = HairSmoothing::create();
    ASSERT_NE(smoothing, nullptr);

    EXPECT_EQ(smoothing->name(), "hairSmoothing");
    ASSERT_NE(smoothing->shader().m_package, nullptr);
    EXPECT_FALSE(smoothing->shader().m_package().empty());
}

TEST(HairSmoothingTest, RefusesSettingsOutOfRange) {
    EXPECT_NE(HairSmoothing::create({.m_reach = 0.0f, .m_softness = 0.0f}), nullptr);
    EXPECT_NE(HairSmoothing::create({.m_reach = 16.0f, .m_softness = 4.0f}), nullptr);
    EXPECT_EQ(HairSmoothing::create({.m_reach = -0.1f}), nullptr);
    EXPECT_EQ(HairSmoothing::create({.m_reach = 16.1f}), nullptr);
    EXPECT_EQ(HairSmoothing::create({.m_softness = 4.1f}), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
