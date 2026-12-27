#include "MakersDozen/Driving/DriverInput.h"

#include <algorithm>
#include <optional>
#include <utility>

#include "Junk/Input/Binding.h"
#include "Junk/Platform/Gamepad.h"
#include "Junk/Platform/Key.h"

namespace MakersDozen::Driving {

using Junk::Input::ActionId;
using Junk::Input::ActionKind;
using Junk::Input::GamepadAxisBinding;
using Junk::Input::GamepadButtonBinding;
using Junk::Input::KeyBinding;
using Junk::Platform::GamepadAxis;
using Junk::Platform::GamepadButton;
using Junk::Platform::Key;

std::unique_ptr<DriverInput> DriverInput::create() {
    std::unique_ptr<DriverInput> made(new DriverInput());
    return made->bindUsual() ? std::move(made) : nullptr;
}

bool DriverInput::bindUsual() {
    const std::optional<ActionId> throttle = m_actions.addAction("throttle", ActionKind::AXIS);
    const std::optional<ActionId> steer = m_actions.addAction("steer", ActionKind::AXIS);
    const std::optional<ActionId> handBrake = m_actions.addAction("handBrake", ActionKind::BUTTON);
    if (!throttle.has_value() || !steer.has_value() || !handBrake.has_value()) {
        return false;
    }
    m_throttle = *throttle;
    m_steer = *steer;
    m_handBrake = *handBrake;
    return m_actions.bind(m_throttle, KeyBinding{Key::W, 1.0f}) &&
           m_actions.bind(m_throttle, KeyBinding{Key::UP, 1.0f}) &&
           m_actions.bind(m_throttle, KeyBinding{Key::S, -1.0f}) &&
           m_actions.bind(m_throttle, KeyBinding{Key::DOWN, -1.0f}) &&
           m_actions.bind(m_throttle, GamepadAxisBinding{GamepadAxis::RIGHT_TRIGGER, 1.0f}) &&
           m_actions.bind(m_throttle, GamepadAxisBinding{GamepadAxis::LEFT_TRIGGER, -1.0f}) &&
           m_actions.bind(m_steer, KeyBinding{Key::A, 1.0f}) && m_actions.bind(m_steer, KeyBinding{Key::LEFT, 1.0f}) &&
           m_actions.bind(m_steer, KeyBinding{Key::D, -1.0f}) &&
           m_actions.bind(m_steer, KeyBinding{Key::RIGHT, -1.0f}) &&
           m_actions.bind(m_steer, GamepadAxisBinding{GamepadAxis::LEFT_X, -1.0f}) &&
           m_actions.bind(m_handBrake, KeyBinding{Key::SPACE}) &&
           m_actions.bind(m_handBrake, GamepadButtonBinding{GamepadButton::SOUTH});
}

void DriverInput::update(std::span<const Junk::Platform::Event> events) {
    m_actions.beginFrame();
    m_actions.handleEvents(events);
}

void DriverInput::setExtra(const Controls& extra) noexcept {
    m_extra = extra;
}

Controls DriverInput::controls() const {
    return {
        .m_throttle = std::clamp(m_actions.value(m_throttle) + m_extra.m_throttle, -1.0f, 1.0f),
        .m_steer = std::clamp(m_actions.value(m_steer) + m_extra.m_steer, -1.0f, 1.0f),
        .m_handBrake = std::clamp(m_actions.value(m_handBrake) + m_extra.m_handBrake, 0.0f, 1.0f)};
}

Junk::Input::ActionMap& DriverInput::actions() noexcept {
    return m_actions;
}

}  // namespace MakersDozen::Driving
