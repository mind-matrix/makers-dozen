#include "MakersDozen/Driving/DriverInput.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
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
    const std::array<std::tuple<ActionId*, std::string_view, ActionKind>, 7> actions{{
        {&m_throttle, "throttle", ActionKind::AXIS},
        {&m_steer, "steer", ActionKind::AXIS},
        {&m_handBrake, "handBrake", ActionKind::BUTTON},
        {&m_power, "power", ActionKind::AXIS},
        {&m_turn, "turn", ActionKind::AXIS},
        {&m_climb, "climb", ActionKind::AXIS},
        {&m_slide, "slide", ActionKind::AXIS},
    }};
    for (const auto& [action, name, kind] : actions) {
        const std::optional<ActionId> added = m_actions.addAction(std::string(name), kind);
        if (!added.has_value()) {
            return false;
        }
        *action = *added;
    }
    const auto bindKeys = [&](ActionId action, Key more, Key less) {
        return m_actions.bind(action, KeyBinding{more, 1.0f}) && m_actions.bind(action, KeyBinding{less, -1.0f});
    };
    const auto bindAxis = [&](ActionId action, GamepadAxis axis, float scale) {
        return m_actions.bind(action, GamepadAxisBinding{axis, scale});
    };
    const auto bindTriggers = [&](ActionId action) {
        return bindAxis(action, GamepadAxis::RIGHT_TRIGGER, 1.0f) && bindAxis(action, GamepadAxis::LEFT_TRIGGER, -1.0f);
    };
    return bindKeys(m_throttle, Key::W, Key::S) && bindKeys(m_throttle, Key::UP, Key::DOWN) &&
           bindTriggers(m_throttle) && bindKeys(m_steer, Key::A, Key::D) && bindKeys(m_steer, Key::LEFT, Key::RIGHT) &&
           bindAxis(m_steer, GamepadAxis::LEFT_X, -1.0f) && m_actions.bind(m_handBrake, KeyBinding{Key::SPACE}) &&
           m_actions.bind(m_handBrake, GamepadButtonBinding{GamepadButton::SOUTH}) &&
           bindKeys(m_power, Key::W, Key::S) && bindTriggers(m_power) && bindKeys(m_turn, Key::A, Key::D) &&
           bindAxis(m_turn, GamepadAxis::LEFT_X, -1.0f) && bindKeys(m_climb, Key::UP, Key::DOWN) &&
           bindAxis(m_climb, GamepadAxis::LEFT_Y, 1.0f) && bindKeys(m_slide, Key::LEFT, Key::RIGHT) &&
           bindAxis(m_slide, GamepadAxis::RIGHT_X, -1.0f);
}

void DriverInput::update(std::span<const Junk::Platform::Event> events) {
    m_actions.beginFrame();
    m_actions.handleEvents(events);
}

void DriverInput::setExtra(const Controls& extra) noexcept {
    m_extra = extra;
}

void DriverInput::setStyle(Vehicles::BodyStyle style) noexcept {
    m_style = style;
}

Controls DriverInput::controls() const {
    const bool flies = Vehicles::isAircraft(m_style);
    const bool slides = Vehicles::isHelicopter(m_style);
    const auto both = [](float own, float extra) { return std::clamp(own + extra, -1.0f, 1.0f); };
    const float aside = flies ? m_actions.value(m_slide) : 0.0f;
    const float steer = flies ? m_actions.value(m_turn) + (slides ? 0.0f : aside) : m_actions.value(m_steer);
    return {
        .m_throttle = both(m_actions.value(flies ? m_power : m_throttle), m_extra.m_throttle),
        .m_steer = both(steer, m_extra.m_steer),
        .m_handBrake = std::clamp(m_actions.value(m_handBrake) + m_extra.m_handBrake, 0.0f, 1.0f),
        .m_climb = flies ? both(m_actions.value(m_climb), m_extra.m_climb) : 0.0f,
        .m_slide = slides ? both(aside, m_extra.m_slide) : 0.0f};
}

Junk::Input::ActionMap& DriverInput::actions() noexcept {
    return m_actions;
}

}  // namespace MakersDozen::Driving
