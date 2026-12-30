#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "Junk/Platform/Event.h"
#include "MakersDozen/Driving/DriverInput.h"

namespace MakersDozen::Driving {
namespace {

using Junk::Platform::Event;
using Junk::Platform::GamepadAxis;
using Junk::Platform::GamepadAxisEvent;
using Junk::Platform::GamepadButton;
using Junk::Platform::GamepadButtonEvent;
using Junk::Platform::GamepadConnectionEvent;
using Junk::Platform::Key;
using Junk::Platform::KeyEvent;

struct InputCase {
    std::string m_name{};
    std::vector<Event> m_events{};
    Controls m_wanted{};
};

class DriverInputTest : public testing::TestWithParam<InputCase> {};

TEST_P(DriverInputTest, DrivesAsThePlayerSays) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->update(GetParam().m_events);
    const Controls controls = input->controls();
    EXPECT_FLOAT_EQ(controls.m_throttle, GetParam().m_wanted.m_throttle);
    EXPECT_FLOAT_EQ(controls.m_steer, GetParam().m_wanted.m_steer);
    EXPECT_FLOAT_EQ(controls.m_handBrake, GetParam().m_wanted.m_handBrake);
    EXPECT_FLOAT_EQ(controls.m_brake, 0.0f);
}

INSTANTIATE_TEST_SUITE_P(
    Devices,
    DriverInputTest,
    testing::Values(
        InputCase{"Nothing", {}, {}},
        InputCase{"Letters", {KeyEvent{Key::W, true}, KeyEvent{Key::A, true}}, {.m_throttle = 1.0f, .m_steer = 1.0f}},
        InputCase{"Arrows", {KeyEvent{Key::DOWN, true}, KeyEvent{Key::RIGHT, true}}, {.m_throttle = -1, .m_steer = -1}},
        InputCase{"Released", {KeyEvent{Key::W, true}, KeyEvent{Key::W, false}}, {}},
        InputCase{"SpaceBar", {KeyEvent{Key::SPACE, true}}, {.m_handBrake = 1.0f}},
        InputCase{
            "LeftTrigger",
            {GamepadConnectionEvent{1, true}, GamepadAxisEvent{1, GamepadAxis::LEFT_TRIGGER, 1.0f}},
            {.m_throttle = -1.0f}},
        InputCase{
            "Gamepad",
            {GamepadConnectionEvent{1, true},
             GamepadAxisEvent{1, GamepadAxis::RIGHT_TRIGGER, 1.0f},
             GamepadAxisEvent{1, GamepadAxis::LEFT_X, -1.0f},
             GamepadButtonEvent{1, GamepadButton::SOUTH, true}},
            {.m_throttle = 1.0f, .m_steer = 1.0f, .m_handBrake = 1.0f}}),
    [](const testing::TestParamInfo<InputCase>& input) { return input.param.m_name; });

TEST(DriverInputExtraTest, AddsControlsOfAnotherKind) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->setExtra({.m_throttle = 0.5f, .m_steer = -0.25f, .m_handBrake = 1.0f});
    EXPECT_FLOAT_EQ(input->controls().m_throttle, 0.5f);
    EXPECT_FLOAT_EQ(input->controls().m_steer, -0.25f);
    EXPECT_FLOAT_EQ(input->controls().m_handBrake, 1.0f);
    input->update(std::vector<Event>{KeyEvent{Key::W, true}});
    EXPECT_FLOAT_EQ(input->controls().m_throttle, 1.0f);
}

TEST(DriverInputFlightTest, APlaneClimbsAndTurnsWithTheArrows) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->setStyle(Vehicles::BodyStyle::AIRLINER);
    input->update(std::vector<Event>{KeyEvent{Key::W, true}, KeyEvent{Key::DOWN, true}, KeyEvent{Key::LEFT, true}});
    const Controls controls = input->controls();
    EXPECT_FLOAT_EQ(controls.m_throttle, 1.0f);
    EXPECT_FLOAT_EQ(controls.m_climb, -1.0f);
    EXPECT_FLOAT_EQ(controls.m_steer, 1.0f);
    EXPECT_FLOAT_EQ(controls.m_slide, 0.0f);
}

TEST(DriverInputFlightTest, AHelicopterSlidesWithTheArrowsAndTurnsWithTheLetters) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->setStyle(Vehicles::BodyStyle::LIGHT_HELICOPTER);
    input->update(std::vector<Event>{KeyEvent{Key::UP, true}, KeyEvent{Key::RIGHT, true}, KeyEvent{Key::A, true}});
    const Controls controls = input->controls();
    EXPECT_FLOAT_EQ(controls.m_throttle, 0.0f);
    EXPECT_FLOAT_EQ(controls.m_climb, 1.0f);
    EXPECT_FLOAT_EQ(controls.m_steer, 1.0f);
    EXPECT_FLOAT_EQ(controls.m_slide, -1.0f);
}

TEST(DriverInputFlightTest, AGamepadFliesWithItsSticks) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->setStyle(Vehicles::BodyStyle::TRANSPORT_HELICOPTER);
    input->update(std::vector<Event>{
        GamepadConnectionEvent{1, true},
        GamepadAxisEvent{1, GamepadAxis::LEFT_Y, 1.0f},
        GamepadAxisEvent{1, GamepadAxis::RIGHT_X, 1.0f}});
    EXPECT_FLOAT_EQ(input->controls().m_climb, 1.0f);
    EXPECT_FLOAT_EQ(input->controls().m_slide, -1.0f);
}

TEST(DriverInputFlightTest, ExtraControlsClimbAndSlideInTheAirOnly) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    input->setExtra({.m_climb = 0.5f, .m_slide = -0.5f});
    EXPECT_FLOAT_EQ(input->controls().m_climb, 0.0f);
    EXPECT_FLOAT_EQ(input->controls().m_slide, 0.0f);
    input->setStyle(Vehicles::BodyStyle::LIGHT_HELICOPTER);
    EXPECT_FLOAT_EQ(input->controls().m_climb, 0.5f);
    EXPECT_FLOAT_EQ(input->controls().m_slide, -0.5f);
}

TEST(DriverInputExtraTest, CanBeBoundAnew) {
    const std::unique_ptr<DriverInput> input = DriverInput::create();
    ASSERT_NE(input, nullptr);
    ASSERT_TRUE(input->actions().loadBindings("throttle key:I\n"));
    input->update(std::vector<Event>{KeyEvent{Key::I, true}, KeyEvent{Key::D, true}});
    EXPECT_FLOAT_EQ(input->controls().m_throttle, 1.0f);
    EXPECT_FLOAT_EQ(input->controls().m_steer, -1.0f);
}

}  // namespace
}  // namespace MakersDozen::Driving
