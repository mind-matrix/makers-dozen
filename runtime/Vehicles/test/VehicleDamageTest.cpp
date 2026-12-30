#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>

#include "MakersDozen/Vehicles/VehicleDamage.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

constexpr PartSet bit(Part part) {
    return setOf(part);
}

class VehicleDamageTest : public testing::Test {
protected:
    /// Something that comes at the middle of the nose at `speed` metres a second.
    [[nodiscard]] Blow headOn(float speed) const {
        return {.m_point = {0.0f, 0.5f, m_frame.m_nose}, .m_velocity = {0.0f, 0.0f, -speed}, .m_radius = 0.8f};
    }

    VehicleRecipe m_recipe{};
    VehicleFrame m_frame = frameOf(m_recipe);
    VehicleRig m_rig = rigOf(m_recipe);
    VehicleDamage m_damage{m_frame, m_rig};
};

TEST_F(VehicleDamageTest, TakesNoHarmFromAKnockAtTwelveKilometresAnHour) {
    EXPECT_EQ(m_damage.hit(headOn(3.3f)), 0u);

    EXPECT_FALSE(m_damage.dents().isDented());
    EXPECT_FALSE(m_damage.scrapes().isScraped());
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 0.0f);
}

TEST_F(VehicleDamageTest, IsCrushedLessThanACarInACrashTestAgainstAWall) {
    m_damage.hit(headOn(15.6f));

    const float depth = -m_damage.dents().at({0.0f, 0.5f, m_frame.m_nose}).m_shift.z;
    EXPECT_GT(depth, 0.25f);
    EXPECT_LT(depth, 0.45f);
}

TEST_F(VehicleDamageTest, LandsHardWithoutADentButNotFromTheThirdFloor) {
    const auto landing = [this](float speed) {
        return Blow{.m_point = {0.0f, m_frame.m_sill, 1.0f}, .m_velocity = {0.0f, speed, 0.0f}, .m_radius = 1.0f};
    };

    EXPECT_EQ(m_damage.hit(landing(6.5f)), 0u);
    EXPECT_FALSE(m_damage.dents().isDented());

    m_damage.hit(landing(14.0f));
    EXPECT_TRUE(m_damage.dents().isDented());
}

TEST_F(VehicleDamageTest, ItsRoofIsNotAsSturdyAsItsFrame) {
    m_damage.hit({.m_point = {0.0f, m_frame.m_roofHeight, 0.0f}, .m_velocity = {0.0f, -6.5f, 0.0f}, .m_radius = 1.0f});

    EXPECT_TRUE(m_damage.dents().isDented());
}

TEST_F(VehicleDamageTest, RollingOverDentsItsRoofWhereABumperWouldTakeNoHarm) {
    m_damage.hit({.m_point = {0.4f, m_frame.m_roofHeight, 0.0f}, .m_velocity = {0.0f, -3.0f, 0.0f}, .m_radius = 0.6f});

    EXPECT_LT(m_damage.dents().at({0.4f, m_frame.m_roofHeight, 0.0f}).m_shift.y, -0.02f);
    EXPECT_TRUE(m_damage.scrapes().isScraped());
}

TEST_F(VehicleDamageTest, ACrashScratchesThePaintWhereItHits) {
    m_damage.hit(headOn(10.0f));

    EXPECT_GT(m_damage.scrapes().at({0.0f, 0.5f, m_frame.m_nose}, {0.0f, 0.0f, 1.0f}), 0.1f);
    EXPECT_FLOAT_EQ(m_damage.scrapes().at({0.0f, 0.5f, m_frame.m_tail}, {0.0f, 0.0f, -1.0f}), 0.0f);
}

TEST_F(VehicleDamageTest, ItsEngineSurvivesATownCrashAndNotTwoOnAMotorway) {
    m_damage.hit(headOn(7.0f));
    EXPECT_LT(m_damage.engineDamage(), 0.05f);

    m_damage.hit(headOn(15.6f));
    EXPECT_GT(m_damage.engineDamage(), 0.25f);
    EXPECT_LT(m_damage.engineDamage(), 0.75f);

    m_damage.hit(headOn(30.0f));
    EXPECT_FLOAT_EQ(m_damage.engineDamage(), 1.0f);
}

TEST_F(VehicleDamageTest, BlowsAwayFromItsEngineDoNotHarmIt) {
    m_damage.hit({.m_point = {0.0f, 0.5f, m_frame.m_tail}, .m_velocity = {0.0f, 0.0f, 25.0f}, .m_radius = 0.8f});
    m_damage.hit({.m_point = {m_frame.m_halfWidth, 0.6f, -0.5f}, .m_velocity = {-20.0f, 0.0f, 0.0f}, .m_radius = 0.6f});

    EXPECT_FLOAT_EQ(m_damage.engineDamage(), 0.0f);
}

TEST_F(VehicleDamageTest, WearsItsEngineUntilItIsDoneFor) {
    m_damage.wearEngine(0.4f);
    EXPECT_FLOAT_EQ(m_damage.engineDamage(), 0.4f);

    m_damage.wearEngine(3.0f);
    EXPECT_FLOAT_EQ(m_damage.engineDamage(), 1.0f);
}

TEST_F(VehicleDamageTest, ABicycleHasNoEngineToHarm) {
    const VehicleRecipe recipe = TestSupport::usual(BodyStyle::BICYCLE);
    VehicleDamage bicycle{frameOf(recipe), rigOf(recipe)};

    bicycle.wearEngine(0.4f);
    bicycle.hit({.m_point = {0.0f, 0.5f, frameOf(recipe).m_nose}, .m_velocity = {0.0f, 0.0f, -20.0f}});

    EXPECT_FLOAT_EQ(bicycle.engineDamage(), 0.0f);
}

TEST_F(VehicleDamageTest, ACrashDentsAMotorcycleLessThanACar) {
    const VehicleRecipe recipe = TestSupport::usual(BodyStyle::RACING_BIKE);
    const VehicleFrame frame = frameOf(recipe);
    VehicleDamage motorcycle{frame, rigOf(recipe)};
    const Vec3 nose{0.0f, 0.7f, frame.m_nose};

    motorcycle.hit({.m_point = nose, .m_velocity = {0.0f, 0.0f, -15.6f}, .m_radius = 0.8f});
    m_damage.hit(headOn(15.6f));

    const float depth = -motorcycle.dents().at(nose).m_shift.z;
    EXPECT_GT(depth, 0.10f);
    EXPECT_LT(depth, 0.7f * -m_damage.dents().at({0.0f, 0.5f, m_frame.m_nose}).m_shift.z);
}

TEST_F(VehicleDamageTest, BendsTheWheelThatIsHitInwards) {
    const Vec3 wheel = m_frame.wheelMiddle(0, true);
    m_damage.hit({.m_point = wheel + Vec3{0.1f, 0.0f, 0.2f}, .m_velocity = {-10.0f, 0.0f, 0.0f}, .m_radius = 0.2f});

    const WheelBend& bent = m_damage.bendOf(wheelIndex(0, true));
    EXPECT_LT(bent.m_toe, -0.02f);
    EXPECT_LT(bent.m_camber, -0.02f);
    for (const std::size_t other : {wheelIndex(0, false), wheelIndex(1, true), wheelIndex(1, false)}) {
        EXPECT_EQ(m_damage.bendOf(other), WheelBend{}) << other;
    }
}

TEST_F(VehicleDamageTest, NeverBendsAWheelTooFarToTurn) {
    for (int blow = 0; blow < 20; ++blow) {
        m_damage.hit({.m_point = m_frame.wheelMiddle(1, false), .m_velocity = {25.0f, 0.0f, 1.0f}, .m_radius = 0.4f});
    }

    EXPECT_LT(std::abs(m_damage.bendOf(wheelIndex(1, false)).m_toe), 0.2f);
    EXPECT_LT(std::abs(m_damage.bendOf(wheelIndex(1, false)).m_camber), 0.2f);
}

TEST_F(VehicleDamageTest, ItsBumperHangsDownAtTheEndThatWasHit) {
    EXPECT_FLOAT_EQ(m_damage.sagOf(Part::BUMPER_FRONT), 0.0f);
    VehicleDamage other{m_frame, m_rig};
    const auto corner = [this](float side) {
        return Blow{
            .m_point = {side * 0.4f, 0.5f, m_frame.m_nose}, .m_velocity = {0.0f, 0.0f, -17.0f}, .m_radius = 0.3f};
    };

    m_damage.hit(corner(1.0f));
    other.hit(corner(-1.0f));

    ASSERT_LT(m_damage.damageOf(Part::BUMPER_FRONT), 1.0f);
    EXPECT_GT(m_damage.sagOf(Part::BUMPER_FRONT), 0.01f);
    EXPECT_LT(other.sagOf(Part::BUMPER_FRONT), -0.01f);
    EXPECT_FLOAT_EQ(m_damage.sagOf(Part::BUMPER_REAR), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.sagOf(Part::BONNET), 0.0f);
}

TEST_F(VehicleDamageTest, DamagesWhatIsHitAndNothingAtTheOtherEnd) {
    m_damage.hit(headOn(8.0f));

    EXPECT_GT(m_damage.damageOf(Part::BUMPER_FRONT), 0.1f);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_REAR), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BOOT), 0.0f);
}

TEST_F(VehicleDamageTest, TearsAPartOffOnce) {
    EXPECT_NE(m_damage.hit(headOn(24.0f)) & bit(Part::BUMPER_FRONT), 0u);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 1.0f);

    EXPECT_EQ(m_damage.hit(headOn(24.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

TEST_F(VehicleDamageTest, NeverTearsOffTheBodyOrWhatIsNotThere) {
    PartSet torn = 0;
    for (int blow = 0; blow < 20; ++blow) {
        for (const float along : {m_frame.m_nose, m_frame.m_cowl, 0.0f, m_frame.m_rearBase, m_frame.m_tail}) {
            torn |= m_damage.hit(
                {.m_point = {m_frame.m_halfWidth, 0.7f, along}, .m_velocity = {-25.0f, 0.0f, 0.0f}, .m_radius = 1.0f});
        }
    }

    EXPECT_NE(torn & bit(Part::DOOR_FRONT_LEFT), 0u);
    EXPECT_EQ(torn & (bit(Part::BODY) | bit(Part::STEERING_WHEEL) | bit(Part::BOOT_RIGHT)), 0u);
}

TEST_F(VehicleDamageTest, LeavesABrokenDoorAjar) {
    const Vec3 hinge = m_rig[Part::DOOR_FRONT_LEFT].m_pivot;
    const Blow blow{.m_point = hinge + Vec3{0.0f, 0.0f, -0.55f}, .m_velocity = {-14.0f, 0.0f, 0.0f}, .m_radius = 0.3f};
    EXPECT_FLOAT_EQ(m_damage.gapeOf(Part::DOOR_FRONT_LEFT), 0.0f);

    m_damage.hit(blow);

    EXPECT_LT(m_damage.damageOf(Part::DOOR_FRONT_LEFT), 1.0f);
    EXPECT_GT(m_damage.gapeOf(Part::DOOR_FRONT_LEFT), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.gapeOf(Part::DOOR_FRONT_RIGHT), 0.0f);
}

TEST_F(VehicleDamageTest, LosesTheMirrorWithTheDoorItHangsOn) {
    const Vec3 hinge = m_rig[Part::DOOR_FRONT_LEFT].m_pivot;
    const Blow blow{.m_point = hinge + Vec3{0.0f, -0.1f, -0.55f}, .m_velocity = {-30.0f, 0.0f, 0.0f}, .m_radius = 0.8f};

    const PartSet torn = m_damage.hit(blow);

    EXPECT_NE(torn & bit(Part::DOOR_FRONT_LEFT), 0u);
    EXPECT_NE(torn & bit(Part::MIRROR_LEFT), 0u);
    EXPECT_EQ(torn & bit(Part::MIRROR_RIGHT), 0u);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::MIRROR_LEFT), 1.0f);
}

TEST_F(VehicleDamageTest, DoesNotTearOffWhatIsGone) {
    m_damage.tearOff(Part::BUMPER_FRONT);

    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 1.0f);
    EXPECT_EQ(m_damage.hit(headOn(24.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

/// An aircraft of a style that takes blows.
struct Struck {
    explicit Struck(BodyStyle style) :
            m_frame(frameOf({.m_body = style})), m_rig(rigOf({.m_body = style})), m_damage(m_frame, m_rig) {
    }

    VehicleFrame m_frame;
    VehicleRig m_rig;
    VehicleDamage m_damage;
};

TEST(AircraftDamageTest, ABlowToTheTipOfAWingTearsThatOffWithItsPropeller) {
    Struck plane(BodyStyle::REGIONAL_AIRLINER);
    const Vec3 tip = plane.m_frame.m_aircraft.m_wingPlate.m_tipFront;

    const PartSet torn = plane.m_damage.hit({.m_point = tip, .m_velocity = {0.0f, 0.0f, -21.0f}, .m_radius = 0.6f});

    EXPECT_NE(torn & bit(Part::WING_LEFT), 0u);
    EXPECT_NE(torn & bit(Part::PROPELLER), 0u);
    EXPECT_EQ(torn & bit(Part::WING_RIGHT), 0u);
    EXPECT_EQ(torn & bit(Part::TAIL), 0u);
}

TEST(AircraftDamageTest, BladesBreakSoonerThanWings) {
    Struck helicopter(BodyStyle::LIGHT_HELICOPTER);
    const Vec3 rim =
        helicopter.m_frame.m_aircraft.m_rotor + Vec3{helicopter.m_frame.m_aircraft.m_rotorRadius, 0.0f, 0.0f};
    Struck plane(BodyStyle::AIRLINER);
    const Vec3 tip = plane.m_frame.m_aircraft.m_wingPlate.m_tipFront;
    const Vec3 velocity{0.0f, 0.0f, -9.0f};

    EXPECT_NE(
        helicopter.m_damage.hit({.m_point = rim, .m_velocity = velocity, .m_radius = 0.4f}) & bit(Part::ROTOR_BLADES),
        0u);
    EXPECT_EQ(
        plane.m_damage.hit({.m_point = tip, .m_velocity = velocity, .m_radius = 0.4f}) & bit(Part::WING_LEFT), 0u);
}

TEST(AircraftDamageTest, AHeavyCrashOnTheNoseTearsWingsAndTailOff) {
    const PartSet all = bit(Part::WING_LEFT) | bit(Part::WING_RIGHT) | bit(Part::TAIL);
    const auto crash = [&](float speed) {
        Struck plane(BodyStyle::AIRLINER);
        return plane.m_damage.hit(
                   {.m_point = {0.0f, 3.0f, plane.m_frame.m_nose},
                    .m_velocity = {0.0f, 0.0f, -speed},
                    .m_radius = 1.0f}) &
               all;
    };

    EXPECT_EQ(crash(20.0f), 0u);
    EXPECT_EQ(crash(55.0f), all);
}

TEST_F(VehicleDamageTest, IsAsNewAfterRepair) {
    m_damage.hit(headOn(20.0f));
    m_damage.hit({.m_point = m_frame.wheelMiddle(0, true), .m_velocity = {-10.0f, 0.0f, 0.0f}, .m_radius = 0.2f});
    m_damage.scrape({.m_point = {m_frame.m_halfWidth, 0.6f, 0.0f}, .m_slide = {0.0f, 0.0f, -0.5f}});

    m_damage.repair();

    EXPECT_FALSE(m_damage.dents().isDented());
    EXPECT_FALSE(m_damage.scrapes().isScraped());
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.engineDamage(), 0.0f);
    EXPECT_EQ(m_damage.bendOf(wheelIndex(0, true)), WheelBend{});
    EXPECT_NE(m_damage.hit(headOn(24.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
