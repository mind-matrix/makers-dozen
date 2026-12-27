#pragma once

#include <memory>
#include <span>

#include "Junk/Input/ActionMap.h"
#include "Junk/Platform/Event.h"
#include "MakersDozen/Driving/DrivenVehicle.h"

namespace MakersDozen::Driving {

/// Turns what a player does with a keyboard, a gamepad or controls on a screen into `Controls`. The actions are
/// `throttle` (W and S, up and down, the triggers), `steer` (A and D, left and right, the left stick) and `handBrake`
/// (the space bar, the lower button), and players can bind them anew.
class DriverInput final {
public:
    /// Returns `nullptr` when the actions cannot be made.
    [[nodiscard]] static std::unique_ptr<DriverInput> create();

    /// Takes in the events since the last call, once a frame.
    void update(std::span<const Junk::Platform::Event> events);

    /// Adds what a player does with controls that the platform does not know, such as those of a page, until the next
    /// call. Only the throttle, the steering and the hand brake count.
    void setExtra(const Controls& extra) noexcept;

    /// What the player does now.
    [[nodiscard]] Controls controls() const;

    /// The actions, to be bound to other keys or read with others that a game adds.
    [[nodiscard]] Junk::Input::ActionMap& actions() noexcept;

private:
    DriverInput() = default;

    [[nodiscard]] bool bindUsual();

    Junk::Input::ActionMap m_actions;
    Junk::Input::ActionId m_throttle{};
    Junk::Input::ActionId m_steer{};
    Junk::Input::ActionId m_handBrake{};
    Controls m_extra{};
};

}  // namespace MakersDozen::Driving
