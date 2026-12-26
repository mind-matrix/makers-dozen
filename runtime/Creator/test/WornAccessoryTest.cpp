#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "MakersDozen/Creator/WornAccessory.h"

namespace MakersDozen::Creator {
namespace {

[[nodiscard]] std::vector<AccessoryKind> kindsOf(const std::vector<WornAccessory>& worn) {
    std::vector<AccessoryKind> kinds;
    for (const WornAccessory& one : worn) {
        kinds.push_back(one.m_kind);
    }
    return kinds;
}

TEST(WornAccessoryTest, SetsWhatIsNamed) {
    WornAccessory ring;

    EXPECT_TRUE(setAccessoryValue(ring, "", static_cast<double>(AccessoryKind::GEM_RING)));
    EXPECT_TRUE(setAccessoryValue(ring, "Side", 1.0));
    EXPECT_TRUE(setAccessoryValue(ring, "Finger", 2.0));
    EXPECT_TRUE(setAccessoryValue(ring, "Size", 0.5));
    EXPECT_TRUE(setAccessoryValue(ring, "Turn", -30.0));
    EXPECT_TRUE(setAccessoryValue(ring, "Finish3", static_cast<double>(Finish::GEM)));
    EXPECT_TRUE(setAccessoryValue(ring, "Colour3", 0x102030));

    WornAccessory expected{
        .m_kind = AccessoryKind::GEM_RING, .m_side = WornSide::RIGHT, .m_finger = 2, .m_size = 0.5f, .m_turn = -30.0f};
    expected.m_zones[2] = {.m_finish = Finish::GEM, .m_colour = 0x102030};
    EXPECT_EQ(ring, expected);
}

TEST(WornAccessoryTest, BringsValuesIntoTheirRange) {
    WornAccessory worn;

    EXPECT_TRUE(setAccessoryValue(worn, "Finger", 9.0));
    EXPECT_TRUE(setAccessoryValue(worn, "Up", 3.0));
    EXPECT_TRUE(setAccessoryValue(worn, "Along", -3.0));
    EXPECT_TRUE(setAccessoryValue(worn, "Opacity", 7.0));

    EXPECT_EQ(worn.m_finger, FINGERS);
    EXPECT_EQ(worn.m_up, 1.0f);
    EXPECT_EQ(worn.m_along, -1.0f);
    EXPECT_EQ(worn.m_opacity, 1.0f);
}

TEST(WornAccessoryTest, ChangesNothingForOtherNames) {
    WornAccessory worn;

    EXPECT_FALSE(setAccessoryValue(worn, "Finish4", 1.0));
    EXPECT_FALSE(setAccessoryValue(worn, "Colour", 1.0));
    EXPECT_FALSE(setAccessoryValue(worn, "Weight", 1.0));

    EXPECT_EQ(worn, WornAccessory{});
}

TEST(WornAccessoryTest, OnlyTheLastOfTwoHatsIsWorn) {
    const std::array hats{
        WornAccessory{.m_kind = AccessoryKind::FEDORA},
        WornAccessory{.m_kind = AccessoryKind::ROUND_GLASSES},
        WornAccessory{.m_kind = AccessoryKind::BEANIE}};

    EXPECT_EQ(kindsOf(wornTogether(hats)), (std::vector{AccessoryKind::ROUND_GLASSES, AccessoryKind::BEANIE}));
}

TEST(WornAccessoryTest, EachEarWearsItsOwn) {
    const std::array earrings{
        WornAccessory{.m_kind = AccessoryKind::HOOP_EARRING, .m_side = WornSide::LEFT},
        WornAccessory{.m_kind = AccessoryKind::STUD_EARRING, .m_side = WornSide::RIGHT}};

    EXPECT_EQ(wornTogether(earrings).size(), 2u);
}

TEST(WornAccessoryTest, APairTakesThePlaceOfWhatEitherEarWears) {
    const std::array earrings{
        WornAccessory{.m_kind = AccessoryKind::HOOP_EARRING, .m_side = WornSide::LEFT},
        WornAccessory{.m_kind = AccessoryKind::STUD_EARRING, .m_side = WornSide::BOTH}};

    EXPECT_EQ(kindsOf(wornTogether(earrings)), std::vector{AccessoryKind::STUD_EARRING});
}

TEST(WornAccessoryTest, EachFingerWearsOneRing) {
    const std::array rings{
        WornAccessory{.m_kind = AccessoryKind::BAND_RING, .m_finger = 4},
        WornAccessory{.m_kind = AccessoryKind::GEM_RING, .m_finger = 4},
        WornAccessory{.m_kind = AccessoryKind::SIGNET_RING, .m_finger = 5}};

    EXPECT_EQ(kindsOf(wornTogether(rings)), (std::vector{AccessoryKind::GEM_RING, AccessoryKind::SIGNET_RING}));
}

TEST(WornAccessoryTest, AWatchGoesWithABangle) {
    const std::array wrist{
        WornAccessory{.m_kind = AccessoryKind::ROUND_WATCH}, WornAccessory{.m_kind = AccessoryKind::BANGLE}};

    EXPECT_EQ(wornTogether(wrist).size(), 2u);
}

TEST(WornAccessoryTest, OnlyABackpackGoesOverOuterwear) {
    EXPECT_TRUE(isOverOuterwear(AccessoryKind::BACKPACK));
    EXPECT_FALSE(isOverOuterwear(AccessoryKind::PEARL_NECKLACE));
    EXPECT_FALSE(isOverOuterwear(AccessoryKind::ROUND_WATCH));
}

TEST(WornAccessoryTest, NothingIsWornInTheHairUnderAHat) {
    const std::array worn{
        WornAccessory{.m_kind = AccessoryKind::FLOWER_CLIP}, WornAccessory{.m_kind = AccessoryKind::SUN_HAT}};
    const std::array crowned{
        WornAccessory{.m_kind = AccessoryKind::FLOWER_CLIP}, WornAccessory{.m_kind = AccessoryKind::TIARA}};

    EXPECT_EQ(kindsOf(wornTogether(worn)), std::vector{AccessoryKind::SUN_HAT});
    EXPECT_EQ(wornTogether(crowned).size(), 2u);
}

TEST(WornAccessoryTest, OnlyMetalsMirrorInTheirOwnColour) {
    EXPECT_EQ(finishLook(Finish::POLISHED_METAL).m_metalness, 1.0f);
    EXPECT_EQ(finishLook(Finish::LEATHER).m_metalness, 0.0f);
    EXPECT_LT(finishLook(Finish::POLISHED_METAL).m_roughness, finishLook(Finish::BRUSHED_METAL).m_roughness);
}

}  // namespace
}  // namespace MakersDozen::Creator
