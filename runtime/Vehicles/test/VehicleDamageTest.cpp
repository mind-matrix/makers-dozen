#include <gtest/gtest.h>

#include "MakersDozen/Vehicles/VehicleDamage.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t bit(Part part) {
    return 1U << static_cast<std::uint32_t>(part);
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

TEST_F(VehicleDamageTest, TakesNoHarmAtWalkingPace) {
    EXPECT_EQ(m_damage.hit(headOn(1.5f)), 0u);

    EXPECT_FALSE(m_damage.dents().isDented());
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 0.0f);
}

TEST_F(VehicleDamageTest, IsCrushedLikeACarInACrashTestAgainstAWall) {
    m_damage.hit(headOn(15.6f));

    const float depth = -m_damage.dents().at({0.0f, 0.5f, m_frame.m_nose}).m_shift.z;
    EXPECT_GT(depth, 0.40f);
    EXPECT_LT(depth, 0.70f);
}

TEST_F(VehicleDamageTest, DamagesWhatIsHitAndNothingAtTheOtherEnd) {
    m_damage.hit(headOn(8.0f));

    EXPECT_GT(m_damage.damageOf(Part::BUMPER_FRONT), 0.2f);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_REAR), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BOOT), 0.0f);
}

TEST_F(VehicleDamageTest, TearsAPartOffOnce) {
    EXPECT_NE(m_damage.hit(headOn(20.0f)) & bit(Part::BUMPER_FRONT), 0u);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 1.0f);

    EXPECT_EQ(m_damage.hit(headOn(20.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

TEST_F(VehicleDamageTest, NeverTearsOffTheBodyOrWhatIsNotThere) {
    std::uint32_t torn = 0;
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
    const Blow blow{.m_point = hinge + Vec3{0.0f, 0.0f, -0.55f}, .m_velocity = {-8.0f, 0.0f, 0.0f}, .m_radius = 0.3f};
    EXPECT_FLOAT_EQ(m_damage.gapeOf(Part::DOOR_FRONT_LEFT), 0.0f);

    m_damage.hit(blow);

    EXPECT_LT(m_damage.damageOf(Part::DOOR_FRONT_LEFT), 1.0f);
    EXPECT_GT(m_damage.gapeOf(Part::DOOR_FRONT_LEFT), 0.0f);
    EXPECT_FLOAT_EQ(m_damage.gapeOf(Part::DOOR_FRONT_RIGHT), 0.0f);
}

TEST_F(VehicleDamageTest, LosesTheMirrorWithTheDoorItHangsOn) {
    const Vec3 hinge = m_rig[Part::DOOR_FRONT_LEFT].m_pivot;
    const Blow blow{.m_point = hinge + Vec3{0.0f, -0.2f, -0.7f}, .m_velocity = {-25.0f, 0.0f, 0.0f}, .m_radius = 0.8f};

    const std::uint32_t torn = m_damage.hit(blow);

    EXPECT_NE(torn & bit(Part::DOOR_FRONT_LEFT), 0u);
    EXPECT_NE(torn & bit(Part::MIRROR_LEFT), 0u);
    EXPECT_EQ(torn & bit(Part::MIRROR_RIGHT), 0u);
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::MIRROR_LEFT), 1.0f);
}

TEST_F(VehicleDamageTest, DoesNotTearOffWhatIsGone) {
    m_damage.tearOff(Part::BUMPER_FRONT);

    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 1.0f);
    EXPECT_EQ(m_damage.hit(headOn(20.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

TEST_F(VehicleDamageTest, IsAsNewAfterRepair) {
    m_damage.hit(headOn(20.0f));

    m_damage.repair();

    EXPECT_FALSE(m_damage.dents().isDented());
    EXPECT_FLOAT_EQ(m_damage.damageOf(Part::BUMPER_FRONT), 0.0f);
    EXPECT_NE(m_damage.hit(headOn(20.0f)) & bit(Part::BUMPER_FRONT), 0u);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
