#include <gtest/gtest.h>

#include <algorithm>

#include "MakersDozen/Vehicles/DentField.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

class DentFieldTest : public testing::Test {
protected:
    VehicleFrame m_frame = frameOf(VehicleRecipe{});
    DentField m_dents{m_frame};
    Vec3 m_nose{0.0f, 0.5f, m_frame.m_nose};
};

TEST_F(DentFieldTest, IsStraightAtFirst) {
    EXPECT_FALSE(m_dents.isDented());
    EXPECT_EQ(m_dents.at(m_nose), Dent{});
    EXPECT_EQ(m_dents.dents().size(), DentField::ACROSS * DentField::UP * DentField::ALONG);
}

TEST_F(DentFieldTest, CoversTheWholeVehicle) {
    const Vec3 first = m_dents.corner();
    const Vec3 last = first + m_dents.spacing() * Vec3{
                                                      static_cast<float>(DentField::ACROSS - 1),
                                                      static_cast<float>(DentField::UP - 1),
                                                      static_cast<float>(DentField::ALONG - 1)};

    EXPECT_LT(first.x, -m_frame.m_halfWidth);
    EXPECT_GT(last.x, m_frame.m_halfWidth);
    EXPECT_LE(first.y, 0.0f);
    EXPECT_GT(last.y, m_frame.m_roofHeight);
    EXPECT_LT(first.z, m_frame.m_tail);
    EXPECT_GT(last.z, m_frame.m_nose);
}

TEST_F(DentFieldTest, MovesWhatIsPushedAndNothingFarAway) {
    m_dents.push(m_nose, {0.0f, 0.0f, -0.3f}, 0.5f);

    EXPECT_TRUE(m_dents.isDented());
    EXPECT_LT(m_dents.at(m_nose).m_shift.z, -0.15f);
    EXPECT_GT(m_dents.at(m_nose).m_crumple, 0.5f);
    EXPECT_EQ(m_dents.at({0.0f, 0.5f, m_frame.m_tail}), Dent{});
}

TEST_F(DentFieldTest, CrushesTheNoseFlatAndLeavesTheWindscreenWhereItIs) {
    m_dents.push(m_nose, {0.0f, 0.0f, -0.4f}, 1.0f);

    for (const float across : {-0.6f, 0.0f, 0.6f}) {
        EXPECT_LT(m_dents.at({across, 0.5f, m_frame.m_nose}).m_shift.z, -0.22f) << across;
    }
    EXPECT_LT(length(m_dents.at({0.0f, 0.9f, m_frame.m_cowl}).m_shift), 0.10f);
}

TEST_F(DentFieldTest, ANarrowPostCutsInDeeperThanBesideIt) {
    m_dents.push(m_nose, {0.0f, 0.0f, -0.4f}, 0.2f);

    const float middle = -m_dents.at(m_nose).m_shift.z;
    EXPECT_GT(middle, 0.2f);
    for (const float across : {-0.8f, 0.8f}) {
        EXPECT_LT(-m_dents.at({across, 0.5f, m_frame.m_nose}).m_shift.z, 0.25f * middle) << across;
    }
    EXPECT_LT(m_dents.at(m_nose + Vec3{0.0f, 0.0f, -0.4f}).m_shift.z, -0.25f * middle);
}

TEST_F(DentFieldTest, TheBonnetBucklesUpwardsWhenTheNoseIsCrushed) {
    m_dents.push(m_nose, {0.0f, 0.0f, -0.4f}, 1.0f);

    const float middle = 0.5f * (m_frame.m_nose + m_frame.m_cowl);
    EXPECT_GT(m_dents.at({0.0f, m_frame.m_waist.at(middle), middle}).m_shift.y, 0.02f);
    for (const Dent& dent : m_dents.dents()) {
        EXPECT_GE(dent.m_shift.y, 0.0f);
    }
}

TEST_F(DentFieldTest, BendsWithoutAKink) {
    m_dents.push(m_nose, {0.05f, 0.0f, -0.4f}, 0.3f);

    constexpr float STEP = 0.002f;
    const auto slopeAt = [this](float along) {
        const Vec3 at{0.13f, 0.55f, along};
        return (m_dents.at(at).m_shift - m_dents.at(at - Vec3{0.0f, 0.0f, STEP}).m_shift) * (1.0f / STEP);
    };
    for (float along = m_frame.m_nose; along > 0.0f; along -= STEP) {
        ASSERT_LT(length(slopeAt(along) - slopeAt(along - STEP)), 0.1f) << along;
    }
}

TEST_F(DentFieldTest, IgnoresAPushWithoutForceOrWidth) {
    m_dents.push(m_nose, {}, 0.5f);
    m_dents.push(m_nose, {0.0f, 0.0f, -0.3f}, 0.0f);

    EXPECT_FALSE(m_dents.isDented());
}

TEST_F(DentFieldTest, GivesWayLessAtTheCabinThanAtTheNose) {
    DentField side{m_frame};
    const Vec3 door{m_frame.m_halfWidth, 0.6f, 0.5f * (m_frame.m_roofFront + m_frame.m_roofRear)};

    m_dents.push(m_nose, {0.0f, 0.0f, -0.3f}, 0.8f);
    side.push(door, {-0.3f, 0.0f, 0.0f}, 0.8f);

    EXPECT_GT(length(m_dents.at(m_nose).m_shift), 1.6f * length(side.at(door).m_shift));
    EXPECT_GT(length(side.at(door).m_shift), 0.05f);
}

TEST_F(DentFieldTest, NeverPushesMetalThroughItself) {
    for (int blow = 0; blow < 8; ++blow) {
        m_dents.push(m_nose, {0.0f, 0.0f, -0.5f}, 0.7f);
    }

    float before = m_frame.m_nose + 1.0f;
    for (int step = 0; step <= 60; ++step) {
        const Vec3 point{0.0f, 0.5f, m_frame.m_nose - 0.05f * static_cast<float>(step)};
        const float now = point.z + m_dents.at(point).m_shift.z;
        ASSERT_LT(now, before) << step;
        before = now;
    }
}

TEST_F(DentFieldTest, HasADeepestDent) {
    for (int blow = 0; blow < 30; ++blow) {
        m_dents.push(m_nose, {0.0f, 0.0f, -0.5f}, 0.7f);
    }

    const Dent deepest = std::ranges::max(m_dents.dents(), {}, [](const Dent& dent) { return length(dent.m_shift); });
    EXPECT_LE(length(deepest.m_shift), DentField::DEEPEST + 0.05f);
    EXPECT_LE(deepest.m_crumple, 1.0f);
}

TEST_F(DentFieldTest, IsStraightAgainAfterRepair) {
    m_dents.push(m_nose, {0.0f, 0.0f, -0.3f}, 0.5f);

    m_dents.repair();

    EXPECT_FALSE(m_dents.isDented());
    EXPECT_EQ(m_dents.at(m_nose), Dent{});
}

}  // namespace
}  // namespace MakersDozen::Vehicles
