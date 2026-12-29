#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>

#include "MakersDozen/Vehicles/ScrapeMap.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 RIGHT{-1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};

class ScrapeMapTest : public testing::Test {
protected:
    /// A post that slid `way` metres back along the left side and is at `point` now.
    [[nodiscard]] static Scrape alongTheDoor(const Vec3& point, float way) {
        return {.m_point = point, .m_slide = {0.0f, 0.0f, -way}, .m_normal = LEFT, .m_radius = 0.1f};
    }

    VehicleFrame m_frame = frameOf(VehicleRecipe{});
    ScrapeMap m_map{m_frame};
    Vec3 m_door{m_frame.m_halfWidth, 0.6f, 0.0f};
};

TEST_F(ScrapeMapTest, IsWithoutAScratchAtFirst) {
    EXPECT_FALSE(m_map.isScraped());
    EXPECT_FLOAT_EQ(m_map.at(m_door, LEFT), 0.0f);
    EXPECT_EQ(m_map.texels().size(), std::size_t{ScrapeMap::WIDTH} * ScrapeMap::HEIGHT);
}

TEST_F(ScrapeMapTest, ScratchesTheWayThatSomethingWent) {
    m_map.scrape(alongTheDoor(m_door, 1.0f));

    EXPECT_TRUE(m_map.isScraped());
    for (const float back : {0.1f, 0.5f, 0.9f}) {
        EXPECT_GT(m_map.at(m_door + Vec3{0.0f, 0.0f, back}, LEFT), 0.2f) << back;
    }
    EXPECT_FLOAT_EQ(m_map.at(m_door + Vec3{0.0f, 0.0f, -0.4f}, LEFT), 0.0f);
    EXPECT_FLOAT_EQ(m_map.at(m_door + Vec3{0.0f, 0.0f, 1.4f}, LEFT), 0.0f);
    EXPECT_FLOAT_EQ(m_map.at(m_door + Vec3{0.0f, 0.4f, 0.5f}, LEFT), 0.0f);
}

TEST_F(ScrapeMapTest, LeavesTheOtherSidesAlone) {
    m_map.scrape(alongTheDoor(m_door, 1.0f));

    const Vec3 middle = m_door + Vec3{0.0f, 0.0f, 0.5f};
    EXPECT_FLOAT_EQ(m_map.at(middle * Vec3{-1.0f, 1.0f, 1.0f}, RIGHT), 0.0f);
    EXPECT_FLOAT_EQ(m_map.at(middle, UP), 0.0f);
    EXPECT_FLOAT_EQ(m_map.at(middle, AHEAD), 0.0f);
    EXPECT_FLOAT_EQ(m_map.at(middle, AHEAD * -1.0f), 0.0f);
}

TEST_F(ScrapeMapTest, ScratchesTheTopTheFrontAndTheRear) {
    const Vec3 roof{0.2f, m_frame.m_roofHeight, -0.4f};
    const Vec3 nose{0.3f, 0.5f, m_frame.m_nose};
    const Vec3 tail{-0.3f, 0.6f, m_frame.m_tail};

    m_map.scrape({.m_point = roof, .m_slide = {0.0f, 0.0f, 0.5f}, .m_normal = UP});
    m_map.scrape({.m_point = nose, .m_slide = {0.5f, 0.0f, 0.0f}, .m_normal = AHEAD});
    m_map.scrape({.m_point = tail, .m_slide = {0.0f, -0.4f, 0.0f}, .m_normal = AHEAD * -1.0f});

    EXPECT_GT(m_map.at(roof + Vec3{0.0f, 0.0f, -0.25f}, UP), 0.1f);
    EXPECT_GT(m_map.at(nose + Vec3{-0.25f, 0.0f, 0.0f}, AHEAD), 0.1f);
    EXPECT_GT(m_map.at(tail + Vec3{0.0f, 0.2f, 0.0f}, AHEAD * -1.0f), 0.1f);
}

TEST_F(ScrapeMapTest, RemembersWhichWayTheScratchesRun) {
    const auto directionOf = [](const ScrapeMap& map) {
        const ScrapeMap::Texel most = std::ranges::max(map.texels(), {}, [](const auto& texel) { return texel[2]; });
        const auto part = [](std::uint8_t value) { return static_cast<float>(value) / 127.5f - 1.0f; };
        return 0.5f * std::atan2(part(most[1]), part(most[0]));
    };
    ScrapeMap slanted{m_frame};

    m_map.scrape(alongTheDoor(m_door, 0.5f));
    slanted.scrape({.m_point = m_door, .m_slide = {0.0f, 0.3f, 0.3f}, .m_normal = LEFT});

    EXPECT_NEAR(directionOf(m_map), 0.0f, 0.02f);
    EXPECT_NEAR(directionOf(slanted), 0.785f, 0.02f);
}

TEST_F(ScrapeMapTest, ScratchesDeeperTheLongerItGoesOnAndTheHarderItIs) {
    const Vec3 middle = m_door + Vec3{0.0f, 0.0f, 0.1f};
    m_map.scrape(alongTheDoor(m_door, 0.2f));
    const float once = m_map.at(middle, LEFT);
    for (int step = 0; step < 6; ++step) {
        m_map.scrape(alongTheDoor(m_door, 0.2f));
    }
    ScrapeMap light{m_frame};
    Scrape gentle = alongTheDoor(m_door, 0.2f);
    gentle.m_force = 0.3f;
    light.scrape(gentle);

    EXPECT_GT(m_map.at(middle, LEFT), 1.5f * once);
    EXPECT_LE(m_map.at(middle, LEFT), 1.0f);
    EXPECT_LT(light.at(middle, LEFT), 0.6f * once);
    EXPECT_GT(light.at(middle, LEFT), 0.0f);
}

TEST_F(ScrapeMapTest, IgnoresWhatOnlyTouches) {
    m_map.scrape({.m_point = m_door, .m_slide = {}, .m_normal = LEFT});
    Scrape weightless = alongTheDoor(m_door, 1.0f);
    weightless.m_force = 0.0f;
    m_map.scrape(weightless);

    EXPECT_FALSE(m_map.isScraped());
}

TEST_F(ScrapeMapTest, TakesScrapesBeyondTheEndsOfTheVehicle) {
    m_map.scrape(alongTheDoor({m_frame.m_halfWidth, 0.6f, m_frame.m_tail - 3.0f}, 12.0f));
    m_map.scrape(alongTheDoor({m_frame.m_halfWidth, -9.0f, 0.0f}, 1.0f));

    EXPECT_GT(m_map.at({m_frame.m_halfWidth, 0.6f, m_frame.m_nose}, LEFT), 0.1f);
    EXPECT_GT(m_map.at({m_frame.m_halfWidth, 0.6f, m_frame.m_tail}, LEFT), 0.1f);
}

TEST_F(ScrapeMapTest, TellsOnceWhatChanged) {
    const std::optional<ScrapeArea> whole = m_map.takeChanges();
    ASSERT_TRUE(whole.has_value());
    EXPECT_EQ(whole->m_lastX, ScrapeMap::WIDTH);
    EXPECT_EQ(whole->m_lastY, ScrapeMap::HEIGHT);
    EXPECT_FALSE(m_map.takeChanges().has_value());

    m_map.scrape(alongTheDoor(m_door, 0.3f));

    const std::optional<ScrapeArea> door = m_map.takeChanges();
    ASSERT_TRUE(door.has_value());
    EXPECT_LT(door->m_firstX, door->m_lastX);
    EXPECT_LE(door->m_lastX, ScrapeMap::WIDTH / 2);
    EXPECT_LE(door->m_lastY, ScrapeMap::HEIGHT / 2);
    EXPECT_LT(door->m_lastX - door->m_firstX, 30u);
    for (std::uint32_t y = 0; y < ScrapeMap::HEIGHT; ++y) {
        for (std::uint32_t x = 0; x < ScrapeMap::WIDTH; ++x) {
            const bool isInside = x >= door->m_firstX && x < door->m_lastX && y >= door->m_firstY && y < door->m_lastY;
            ASSERT_TRUE(isInside || m_map.texels()[y * std::size_t{ScrapeMap::WIDTH} + x][2] == 0) << x << ", " << y;
        }
    }
}

TEST_F(ScrapeMapTest, IsPolishedByARepair) {
    m_map.scrape(alongTheDoor(m_door, 1.0f));
    static_cast<void>(m_map.takeChanges());

    m_map.repair();

    EXPECT_FALSE(m_map.isScraped());
    EXPECT_FLOAT_EQ(m_map.at(m_door + Vec3{0.0f, 0.0f, 0.5f}, LEFT), 0.0f);
    EXPECT_TRUE(m_map.takeChanges().has_value());
}

}  // namespace
}  // namespace MakersDozen::Vehicles
