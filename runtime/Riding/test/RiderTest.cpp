#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Riding/Boarding.h"
#include "MakersDozen/Riding/Mount.h"
#include "MakersDozen/Riding/Rider.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "SampleRecipes.h"
#include "TestPerson.h"

namespace MakersDozen::Riding {
namespace {

using Junk::Animation::Standing;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::Part;
using Vehicles::WayIn;

constexpr float FRAME = 1.0f / 60.0f;
/// How long a door takes to swing open.
constexpr float DOOR_SECONDS = 0.9f;
/// Longer than any way in or out takes.
constexpr float LONGEST = 12.0f;
/// How fast a joint may move, in metres a second. Faster than that it jumps.
constexpr float FASTEST = 14.0f;
/// How high a pier is above the water.
constexpr float PIER = 0.6f;
/// How far a hand can be from the middle of what it holds, and a foot from its pedal, on a body too small or too large
/// for the vehicle, in metres.
constexpr float HAND_MISSES = 0.065f;
constexpr float FOOT_MISSES = 0.16f;

class LevelFloor final : public Creator::FloorInterface {
public:
    explicit LevelFloor(float height) : m_height(height) {
    }
    [[nodiscard]] Creator::FloorSpot under(const Vec3&) const override {
        return {.m_height = m_height};
    }

private:
    float m_height;
};

/// Someone who stands with the feet beside each other.
class StandingStill final : public Creator::SteeredMotionInterface {
public:
    explicit StandingStill(const std::array<std::size_t, 2>& ankles) : m_ankles(ankles) {
    }
    void sample(std::span<Transform> pose) const override {
        for (const std::size_t ankle : m_ankles) {
            pose[ankle].translation = {};
        }
    }
    [[nodiscard]] std::uint32_t momentIn(float) const override {
        return 0;
    }
    void sampleMoment(std::uint32_t, std::span<Transform> pose) const override {
        sample(pose);
    }
    [[nodiscard]] float footing() const override {
        return 1.0f;
    }
    [[nodiscard]] std::array<Creator::SteeredHand, 2> hands() const override {
        return {};
    }

private:
    std::array<std::size_t, 2> m_ankles;
};

/// Someone with a body and a vehicle at rest.
class Ride final {
public:
    Ride(BodyStyle style, const Creator::CharacterRecipe& body) :
            m_recipe(Vehicles::TestSupport::usual(style)),
            m_rig(Vehicles::rigOf(m_recipe)),
            m_person(body),
            m_floor(Vehicles::isAfloat(style) ? PIER : 0.0f),
            m_still({m_person.library().rig().m_ankles[0], m_person.library().rig().m_ankles[1]}),
            m_rider(m_person.figure(), m_recipe),
            m_spot(m_rider.spot(m_floor.under({}).m_height)) {
    }

    /// Stands beside the vehicle and gets in.
    void board() {
        m_person.animator().steer(m_still, m_floor);
        m_person.animator().setPlace({.m_position = m_spot.m_place, .m_heading = m_spot.m_heading});
        for (int frame = 0; frame < 30; ++frame) {
            m_person.animator().advance(FRAME);
        }
        std::array<Transform, 2> balls = m_person.balls();
        for (Transform& ball : balls) {
            ball = compose(whereIs({.m_position = m_spot.m_place, .m_heading = m_spot.m_heading}), ball);
        }
        m_rider.board(m_mount, m_spot, balls, m_still);
        m_person.animator().steer(m_rider, m_floor);
    }
    void sit() {
        m_rider.sit(m_mount);
        m_person.animator().steer(m_rider, m_floor);
        frame();
    }
    void leave() {
        m_rider.leave(m_mount, m_spot, m_still);
    }

    void frame() {
        m_rider.advance(FRAME, m_mount);
        openDoor();
        const Creator::CharacterPlace& place = m_rider.place();
        m_person.animator().setPlace(place);
        m_person.animator().advance(FRAME);
    }
    /// Goes on until it is `doing`, and returns how fast a joint moved at most, in metres a second.
    float until(Rider::Doing doing) {
        std::vector<Vec3> before = joints();
        float fastest = 0.0f;
        for (float passed = 0.0f; m_rider.doing() != doing && passed < LONGEST; passed += FRAME) {
            frame();
            const std::vector<Vec3> now = joints();
            for (std::size_t joint = 0; joint < now.size(); ++joint) {
                fastest = std::max(fastest, length(now[joint] - before[joint]) / FRAME);
            }
            m_beyond = std::max(m_beyond, m_person.library().limits().beyond(m_person.animator().locals()));
            before = now;
        }
        return fastest;
    }

    /// Where the joints are in the world.
    [[nodiscard]] std::vector<Vec3> joints() const {
        const Transform place = whereIs(m_rider.place());
        std::vector<Vec3> joints;
        for (const auto& joint : m_person.animator().globals()) {
            joints.push_back(transformPoint(place, joint.translation));
        }
        return joints;
    }
    /// How far the wrist of `side` is from where it holds the controls at rest.
    [[nodiscard]] float handMisses(std::size_t side) const {
        const Vehicles::HandHold& hold = m_rider.driverPlace().m_hands[side];
        const Transform posed = compose(whereIs(m_rider.place()), m_person.posed(side == 0 ? "wrist.L" : "wrist.R"));
        const Vec3 palm = compose(posed, undone(m_person.figure().wristOf(side, {}))).translation;
        const Transform& part = m_mount[hold.m_part];
        return length(palm - transformPoint(part, hold.m_place)) - hold.m_radius;
    }
    [[nodiscard]] float footMisses(std::size_t side) const {
        const Vehicles::FootHold& hold = m_rider.driverPlace().m_feet[side];
        const Transform ball = compose(whereIs(m_rider.place()), m_person.balls()[side]);
        return length(ball.translation - transformPoint(m_mount[hold.m_part], hold.m_place));
    }

    [[nodiscard]] Mount& mount() noexcept {
        return m_mount;
    }
    [[nodiscard]] const Rider& rider() const noexcept {
        return m_rider;
    }
    [[nodiscard]] const Vehicles::VehicleRig& rig() const noexcept {
        return m_rig;
    }
    [[nodiscard]] const Standing& spot() const noexcept {
        return m_spot;
    }
    /// How far a joint has been turned beyond what people can do, in radians.
    [[nodiscard]] float beyond() const noexcept {
        return m_beyond;
    }

private:
    [[nodiscard]] static Transform whereIs(const Creator::CharacterPlace& place) {
        return {.translation = place.m_position, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, place.m_heading)};
    }
    [[nodiscard]] static Transform undone(const Transform& transform) {
        const Quat back = conjugate(transform.rotation);
        return {.translation = rotate(back, transform.translation) * -1.0f, .rotation = back};
    }

    void openDoor() {
        const Part door = m_rider.door();
        if (door == Part::BODY || !m_rig[door].m_isThere) {
            return;
        }
        m_open += std::clamp(m_rider.doorOpen() - m_open, -FRAME / DOOR_SECONDS, FRAME / DOOR_SECONDS);
        const float eased = m_open * m_open * (3.0f - 2.0f * m_open);
        const Vehicles::RigPart& hinge = m_rig[door];
        const Quat turned = Quat::fromAxisAngle(hinge.m_axis, eased * hinge.m_widest);
        m_mount[door] = {.translation = hinge.m_pivot - rotate(turned, hinge.m_pivot), .rotation = turned};
    }

    Vehicles::VehicleRecipe m_recipe;
    Vehicles::VehicleRig m_rig;
    TestSupport::TestPerson m_person;
    LevelFloor m_floor;
    StandingStill m_still;
    Mount m_mount{};
    Rider m_rider;
    Standing m_spot;
    float m_open = 0.0f;
    float m_beyond = 0.0f;
};

struct Someone {
    std::string m_name{};
    Creator::CharacterRecipe m_recipe{};
};

const std::array<Someone, 3> PEOPLE{
    Someone{.m_name = "Usual", .m_recipe = {}},
    Someone{.m_name = "Short", .m_recipe = {.m_heightCentimetres = 150.0f, .m_weight = 0.8f}},
    Someone{.m_name = "Tall", .m_recipe = {.m_heightCentimetres = 200.0f, .m_muscle = 0.9f}}};

class RiderTest : public ::testing::TestWithParam<std::tuple<Vehicles::TestSupport::SampleRecipe, Someone>> {
protected:
    [[nodiscard]] bool sitsAtOnce() const {
        return m_ride.rider().driverPlace().m_wayIn == WayIn::LADDER;
    }

    Ride m_ride{std::get<0>(GetParam()).m_recipe.m_body, std::get<1>(GetParam()).m_recipe};
};

TEST_P(RiderTest, GetsInWithoutAJump) {
    m_ride.board();
    const float fastest = m_ride.until(Rider::Doing::SITTING);

    EXPECT_EQ(m_ride.rider().doing(), Rider::Doing::SITTING);
    if (!sitsAtOnce()) {
        EXPECT_LT(fastest, FASTEST);
    }
    EXPECT_LT(m_ride.beyond(), 0.01f);
}

TEST_P(RiderTest, GetsOutWithoutAJumpAndStandsBesideTheVehicle) {
    m_ride.sit();
    m_ride.leave();
    const float fastest = m_ride.until(Rider::Doing::GONE);

    EXPECT_EQ(m_ride.rider().doing(), Rider::Doing::GONE);
    if (!sitsAtOnce()) {
        EXPECT_LT(fastest, FASTEST);
    }
    EXPECT_LT(m_ride.beyond(), 0.01f);
    EXPECT_LT(length(m_ride.rider().place().m_position - m_ride.spot().m_place), 0.05f);
    EXPECT_NEAR(m_ride.rider().doorOpen(), 0.0f, 1.0e-3f);
}

TEST_P(RiderTest, HoldsTheControlsAndStandsOnThePedals) {
    const Vehicles::DriverPlace& place = m_ride.rider().driverPlace();
    if (!place.m_isSeen) {
        GTEST_SKIP() << "sits out of sight";
    }

    m_ride.sit();

    for (std::size_t side = 0; side < 2; ++side) {
        EXPECT_LT(m_ride.handMisses(side), HAND_MISSES + length(place.m_hands[side].m_slides)) << side;
        if (!isStoodBeside(place) || side == 1) {
            EXPECT_LT(m_ride.footMisses(side), FOOT_MISSES) << side;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    AllStyles,
    RiderTest,
    ::testing::Combine(
        ::testing::ValuesIn([] {
            std::vector<Vehicles::TestSupport::SampleRecipe> usual;
            for (const auto& sample : Vehicles::TestSupport::stylesBetween(BodyStyle::COUPE, BodyStyle::COUNT)) {
                if (sample.m_name.starts_with("Usual")) {
                    usual.push_back({sample.m_name.substr(5), sample.m_recipe});
                }
            }
            return usual;
        }()),
        ::testing::ValuesIn(PEOPLE)),
    [](const auto& test) { return std::get<0>(test.param).m_name + "For" + std::get<1>(test.param).m_name; });

/// How far `part` turns the controls, in radians.
void turn(Ride& ride, Part part, float angle) {
    const Vehicles::RigPart& control = ride.rig()[part];
    const Quat turned = Quat::fromAxisAngle(control.m_axis, angle);
    ride.mount()[part] = {.translation = control.m_pivot - rotate(turned, control.m_pivot), .rotation = turned};
}

TEST(RiderSteeringTest, KeepsTheHandsOnAWheelThatTurnsALittle) {
    Ride ride(BodyStyle::SALOON, {});
    ride.sit();
    const Part wheel = ride.rider().driverPlace().m_hands[0].m_part;

    for (int frame = 1; frame <= 60; ++frame) {
        turn(ride, wheel, 0.01f * static_cast<float>(frame));
        ride.frame();
    }

    EXPECT_LT(ride.handMisses(0), 0.04f);
    EXPECT_LT(ride.handMisses(1), 0.04f);
}

TEST(RiderSteeringTest, SwaysForwardsWhileTheVehicleBrakes) {
    Ride still(BodyStyle::SALOON, {});
    Ride braking(BodyStyle::SALOON, {});
    still.sit();
    braking.sit();
    const std::size_t head = TestSupport::TestPerson::space().findJoint("head").value();

    for (int frame = 1; frame <= 60; ++frame) {
        braking.mount().m_velocity.z -= 8.0f * FRAME;
        still.frame();
        braking.frame();
    }

    EXPECT_GT(braking.joints()[head].z, still.joints()[head].z + 0.02f);
}

TEST(RiderSteeringTest, LiftsTheFootFromTheGroundOnceACycleGoes) {
    Ride ride(BodyStyle::RACING_BIKE, {});
    ride.sit();
    const std::size_t foot = TestSupport::TestPerson::space().findJoint("foot.L").value();
    const float standing = ride.joints()[foot].y;

    ride.mount().m_velocity.z = 8.0f;
    for (int frame = 1; frame <= 90; ++frame) {
        ride.frame();
    }

    EXPECT_GT(ride.joints()[foot].y, standing + 0.15f);
    EXPECT_LT(ride.footMisses(0), FOOT_MISSES);
}

}  // namespace
}  // namespace MakersDozen::Riding
