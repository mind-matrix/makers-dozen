#include <gtest/gtest.h>

#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "Junk/Platform/Event.h"
#include "MakersDozen/Roaming/RoamerInput.h"

namespace MakersDozen::Roaming {
namespace {

using Junk::Platform::Event;
using Junk::Platform::GamepadAxis;
using Junk::Platform::GamepadAxisEvent;
using Junk::Platform::GamepadButton;
using Junk::Platform::GamepadButtonEvent;
using Junk::Platform::GamepadConnectionEvent;
using Junk::Platform::Key;
using Junk::Platform::KeyEvent;

constexpr float NEAR = 1.0e-5f;

struct InputCase {
    std::string m_name{};
    std::vector<Event> m_events{};
    RoamControls m_wanted{};
};

class RoamerInputTest : public testing::TestWithParam<InputCase> {};

TEST_P(RoamerInputTest, SteersAsThePlayerSays) {
    const std::unique_ptr<RoamerInput> input = RoamerInput::create();
    ASSERT_NE(input, nullptr);
    input->update(GetParam().m_events);
    const RoamControls controls = input->controls();
    EXPECT_NEAR(controls.m_way.x, GetParam().m_wanted.m_way.x, NEAR);
    EXPECT_NEAR(controls.m_way.y, GetParam().m_wanted.m_way.y, NEAR);
    EXPECT_NEAR(controls.m_look.x, GetParam().m_wanted.m_look.x, NEAR);
    EXPECT_NEAR(controls.m_look.y, GetParam().m_wanted.m_look.y, NEAR);
    EXPECT_EQ(controls.m_runs, GetParam().m_wanted.m_runs);
    EXPECT_EQ(controls.m_crouches, GetParam().m_wanted.m_crouches);
    EXPECT_EQ(controls.m_jumps, GetParam().m_wanted.m_jumps);
}

constexpr float DIAGONAL = 0.70710678f;

INSTANTIATE_TEST_SUITE_P(
    Devices,
    RoamerInputTest,
    testing::Values(
        InputCase{"Nothing", {}, {}},
        InputCase{"Letters", {KeyEvent{Key::W, true}, KeyEvent{Key::D, true}}, {.m_way = {DIAGONAL, DIAGONAL}}},
        InputCase{"Arrows", {KeyEvent{Key::DOWN, true}}, {.m_way = {0.0f, -1.0f}}},
        InputCase{
            "Shift",
            {KeyEvent{Key::W, true}, KeyEvent{Key::LEFT_SHIFT, true}},
            {.m_way = {0.0f, 1.0f}, .m_runs = true}},
        InputCase{
            "SpaceBarAndC",
            {KeyEvent{Key::SPACE, true}, KeyEvent{Key::C, true}},
            {.m_crouches = true, .m_jumps = true}},
        InputCase{
            "StickALittle",
            {GamepadConnectionEvent{1, true}, GamepadAxisEvent{1, GamepadAxis::LEFT_X, 0.65f}},
            {.m_way = {1.0f, 0.0f}}},
        InputCase{
            "StickAllTheWay",
            {GamepadConnectionEvent{1, true}, GamepadAxisEvent{1, GamepadAxis::LEFT_Y, -1.0f}},
            {.m_way = {0.0f, 1.0f}, .m_runs = true}},
        InputCase{
            "RightStick",
            {GamepadConnectionEvent{1, true},
             GamepadAxisEvent{1, GamepadAxis::RIGHT_X, 1.0f},
             GamepadAxisEvent{1, GamepadAxis::RIGHT_Y, 1.0f}},
            {.m_look = {1.0f, -1.0f}}},
        InputCase{
            "Buttons",
            {GamepadConnectionEvent{1, true},
             GamepadButtonEvent{1, GamepadButton::SOUTH, true},
             GamepadButtonEvent{1, GamepadButton::EAST, true}},
            {.m_crouches = true, .m_jumps = true}}),
    [](const testing::TestParamInfo<InputCase>& testCase) { return testCase.param.m_name; });

TEST(RoamerInputTest, ControlsOnAScreenCount) {
    const std::unique_ptr<RoamerInput> input = RoamerInput::create();
    ASSERT_NE(input, nullptr);
    input->setExtra({.m_way = {0.0f, 1.0f}, .m_jumps = true});
    EXPECT_NEAR(input->controls().m_way.y, 1.0f, NEAR);
    EXPECT_TRUE(input->controls().m_runs);
    EXPECT_TRUE(input->controls().m_jumps);
    input->setExtra({});
    EXPECT_FALSE(input->controls().m_jumps);
}

TEST(RoamerInputTest, GoesWhereThePlayerLooks) {
    const std::unique_ptr<RoamerInput> input = RoamerInput::create();
    ASSERT_NE(input, nullptr);
    input->update(std::vector<Event>{KeyEvent{Key::W, true}});
    const RoamWish ahead = input->wish(0.5f * std::numbers::pi_v<float>);
    EXPECT_NEAR(ahead.m_way.x, 1.0f, NEAR);
    EXPECT_NEAR(ahead.m_way.z, 0.0f, NEAR);

    input->update(std::vector<Event>{KeyEvent{Key::W, false}, KeyEvent{Key::D, true}});
    const RoamWish right = input->wish(0.0f);
    EXPECT_NEAR(right.m_way.x, -1.0f, NEAR);
    EXPECT_NEAR(right.m_way.z, 0.0f, NEAR);
}

}  // namespace
}  // namespace MakersDozen::Roaming
