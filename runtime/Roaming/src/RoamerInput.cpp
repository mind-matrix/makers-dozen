#include "MakersDozen/Roaming/RoamerInput.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Input/ActionMap.h"
#include "Junk/Platform/Event.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Vec2;
using Junk::Input::ActionId;
using InputKind = Junk::Input::ActionKind;
using Junk::Input::GamepadAxisBinding;
using Junk::Input::GamepadButtonBinding;
using Junk::Input::KeyBinding;
using Junk::Platform::GamepadAxis;
using Junk::Platform::GamepadButton;
using Junk::Platform::Key;

/// How far a stick is pushed that has the character run, and how far one that has it walk at its full pace.
constexpr float RUNS_FROM = 0.9f;
constexpr float WALKS_AT = 0.55f;
constexpr float PRESSED = 0.5f;

}  // namespace

std::unique_ptr<RoamerInput> RoamerInput::create() {
    std::unique_ptr<RoamerInput> made(new RoamerInput());
    return made->bindUsual() ? std::move(made) : nullptr;
}

bool RoamerInput::bindUsual() {
    const std::array<std::tuple<ActionId*, std::string_view, InputKind>, 9> actions{{
        {&m_ahead, "ahead", InputKind::AXIS},
        {&m_aside, "aside", InputKind::AXIS},
        {&m_stickAhead, "stickAhead", InputKind::AXIS},
        {&m_stickAside, "stickAside", InputKind::AXIS},
        {&m_lookUp, "lookUp", InputKind::AXIS},
        {&m_lookAside, "lookAside", InputKind::AXIS},
        {&m_run, "run", InputKind::BUTTON},
        {&m_crouch, "crouch", InputKind::BUTTON},
        {&m_jump, "jump", InputKind::BUTTON},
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
    return bindKeys(m_ahead, Key::W, Key::S) && bindKeys(m_ahead, Key::UP, Key::DOWN) &&
           bindKeys(m_aside, Key::D, Key::A) && bindKeys(m_aside, Key::RIGHT, Key::LEFT) &&
           m_actions.bind(m_stickAhead, GamepadAxisBinding{GamepadAxis::LEFT_Y, -1.0f}) &&
           m_actions.bind(m_stickAside, GamepadAxisBinding{GamepadAxis::LEFT_X, 1.0f}) &&
           m_actions.bind(m_lookUp, GamepadAxisBinding{GamepadAxis::RIGHT_Y, -1.0f}) &&
           m_actions.bind(m_lookAside, GamepadAxisBinding{GamepadAxis::RIGHT_X, 1.0f}) &&
           m_actions.bind(m_run, KeyBinding{Key::LEFT_SHIFT}) &&
           m_actions.bind(m_run, GamepadButtonBinding{GamepadButton::RIGHT_SHOULDER}) &&
           m_actions.bind(m_crouch, KeyBinding{Key::C}) &&
           m_actions.bind(m_crouch, GamepadButtonBinding{GamepadButton::EAST}) &&
           m_actions.bind(m_jump, KeyBinding{Key::SPACE}) &&
           m_actions.bind(m_jump, GamepadButtonBinding{GamepadButton::SOUTH});
}

void RoamerInput::update(std::span<const Junk::Platform::Event> events) {
    m_actions.beginFrame();
    m_actions.handleEvents(events);
}

void RoamerInput::setExtra(const RoamControls& extra) noexcept {
    m_extra = extra;
}

RoamControls RoamerInput::controls() const {
    const auto isPressed = [&](ActionId action) { return m_actions.value(action) > PRESSED; };
    const Vec2 keys{m_actions.value(m_aside), m_actions.value(m_ahead)};
    const Vec2 stick = Vec2{m_actions.value(m_stickAside), m_actions.value(m_stickAhead)} + m_extra.m_way;
    const float pushed = std::min(std::hypot(stick.x, stick.y), 1.0f);
    const bool hasKeys = keys.x != 0.0f || keys.y != 0.0f;

    RoamControls controls{
        .m_look = Vec2{m_actions.value(m_lookAside), m_actions.value(m_lookUp)} + m_extra.m_look,
        .m_runs = isPressed(m_run) || m_extra.m_runs || (!hasKeys && pushed > RUNS_FROM),
        .m_crouches = isPressed(m_crouch) || m_extra.m_crouches,
        .m_jumps = isPressed(m_jump) || m_extra.m_jumps};
    const Vec2 way = hasKeys ? keys : stick;
    const float far = std::hypot(way.x, way.y);
    if (far > 0.0f) {
        const float amount = hasKeys ? 1.0f : std::min(pushed / WALKS_AT, 1.0f);
        controls.m_way = way * (amount / far);
    }
    return controls;
}

RoamWish RoamerInput::wish(float heading) const {
    const RoamControls own = controls();
    const float ahead = own.m_way.y;
    const float aside = own.m_way.x;
    return {
        .m_way =
            {ahead * std::sin(heading) - aside * std::cos(heading),
             0.0f,
             ahead * std::cos(heading) + aside * std::sin(heading)},
        .m_runs = own.m_runs,
        .m_crouches = own.m_crouches,
        .m_jumps = own.m_jumps};
}

Junk::Input::ActionMap& RoamerInput::actions() noexcept {
    return m_actions;
}

}  // namespace MakersDozen::Roaming
