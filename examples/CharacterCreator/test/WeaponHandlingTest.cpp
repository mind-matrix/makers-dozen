#include <gtest/gtest.h>

#include <algorithm>
#include <string_view>

#include "WeaponHandling.h"

namespace MakersDozen::CharacterCreator {
namespace {

constexpr float FRAME = 1.0f / 60.0f;

class WeaponHandlingTest : public testing::Test {
protected:
    [[nodiscard]] static const Weapon& called(std::string_view name) {
        return *std::ranges::find(weapons(), name, &Weapon::m_name);
    }

    /// A weapon of which the character has picked up `name`.
    [[nodiscard]] static WeaponHandling held(std::string_view name) {
        WeaponHandling handling(called(name));
        EXPECT_EQ(handling.advance({.m_uses = true}, {.m_isOut = true, .m_isNear = true}, FRAME), "");
        EXPECT_EQ(handling.advance({}, {.m_isOut = true, .m_isThere = true}, FRAME), called(name).m_pick);
        return handling;
    }

    static constexpr WeaponSituation FREE{.m_isOut = true};
    static constexpr WeaponSituation MOVES{.m_isOut = true, .m_isMoving = true};
};

TEST_F(WeaponHandlingTest, WalksUpToAWeaponAndPicksItUp) {
    WeaponHandling handling(called("rifle"));
    EXPECT_EQ(handling.advance({.m_uses = true}, FREE, FRAME), "");
    EXPECT_EQ(handling.state(), WeaponState::LIES);
    EXPECT_EQ(handling.advance({.m_uses = true}, {.m_isOut = true, .m_isNear = true}, FRAME), "");
    EXPECT_EQ(handling.state(), WeaponState::FETCHED);
    EXPECT_EQ(handling.advance({}, {.m_isOut = true, .m_isNear = true}, FRAME), "");
    EXPECT_EQ(handling.advance({}, {.m_isOut = true, .m_isThere = true}, FRAME), "riflePick");
    EXPECT_EQ(handling.state(), WeaponState::HELD);
}

TEST_F(WeaponHandlingTest, LeavesAWeaponItCannotGetTo) {
    WeaponHandling handling(called("sword"));
    EXPECT_EQ(handling.advance({.m_uses = true}, {.m_isOut = true, .m_isNear = true}, FRAME), "");
    EXPECT_EQ(handling.advance({}, {.m_isOut = true, .m_isLost = true}, FRAME), "");
    EXPECT_EQ(handling.state(), WeaponState::LIES);
}

TEST_F(WeaponHandlingTest, AimsForAsLongAsThePlayerDoes) {
    WeaponHandling handling = held("pistol");
    EXPECT_EQ(handling.advance({.m_aims = true}, FREE, FRAME), "pistolRaise");
    EXPECT_EQ(handling.advance({.m_aims = true}, FREE, 10.0f), "");
    EXPECT_EQ(handling.state(), WeaponState::RAISED);
    EXPECT_EQ(handling.advance({}, FREE, WeaponHandling::STAYS_RAISED + FRAME), "pistolLower");
    EXPECT_EQ(handling.state(), WeaponState::HELD);
}

TEST_F(WeaponHandlingTest, RaisesAWeaponBeforeItShoots) {
    WeaponHandling handling = held("rifle");
    EXPECT_EQ(handling.advance({.m_strikes = true}, FREE, FRAME), "rifleRaise");
    EXPECT_EQ(handling.advance({}, MOVES, FRAME), "");
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "rifleFire");
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "");
}

TEST_F(WeaponHandlingTest, KeepsShootingWhileThePlayerDoes) {
    WeaponHandling handling = held("pistol");
    EXPECT_EQ(handling.advance({.m_strikes = true}, FREE, FRAME), "pistolRaise");
    for (int shot = 0; shot < 3; ++shot) {
        EXPECT_EQ(handling.advance({.m_strikes = true}, FREE, FRAME), "pistolFire");
        EXPECT_EQ(handling.advance({.m_strikes = true}, MOVES, FRAME), "");
    }
}

TEST_F(WeaponHandlingTest, SwingsASwordAtOnce) {
    WeaponHandling handling = held("sword");
    EXPECT_EQ(handling.advance({.m_aims = true}, FREE, FRAME), "");
    EXPECT_EQ(handling.advance({.m_strikes = true}, FREE, FRAME), "swordSwing");
    EXPECT_EQ(handling.state(), WeaponState::HELD);
}

TEST_F(WeaponHandlingTest, PutsAWeaponAwayAndTakesItOut) {
    WeaponHandling handling = held("sword");
    EXPECT_EQ(handling.advance({.m_stows = true}, MOVES, FRAME), "");
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "swordSheathe");
    EXPECT_EQ(handling.state(), WeaponState::STOWED);
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "");
    EXPECT_EQ(handling.advance({.m_uses = true}, FREE, FRAME), "swordDraw");
    EXPECT_EQ(handling.state(), WeaponState::HELD);
}

TEST_F(WeaponHandlingTest, LowersAWeaponBeforeItPutsItAway) {
    WeaponHandling handling = held("rifle");
    EXPECT_EQ(handling.advance({.m_aims = true}, FREE, FRAME), "rifleRaise");
    EXPECT_EQ(handling.advance({.m_stows = true}, FREE, FRAME), "rifleLower");
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "rifleSling");
}

TEST_F(WeaponHandlingTest, WaitsWhileTheHandsAreNeeded) {
    WeaponHandling handling = held("pistol");
    EXPECT_EQ(handling.advance({.m_strikes = true}, {.m_isOut = true, .m_climbs = true}, FRAME), "");
    EXPECT_EQ(handling.advance({}, FREE, FRAME), "pistolRaise");
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
