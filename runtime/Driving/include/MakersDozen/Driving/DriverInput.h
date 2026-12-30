#pragma once

#include <memory>
#include <span>

#include "Junk/Input/ActionMap.h"
#include "Junk/Platform/Event.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Driving {

/// Turns what a player does with a keyboard, a gamepad or controls on a screen into `Controls`. The actions are
/// `throttle` (W and S, up and down, the triggers), `steer` (A and D, left and right, the left stick) and `handBrake`
/// (the space bar, the lower button), and for aircraft instead of the first two `power` (W and S, the triggers), `turn`
/// (A and D, the left stick), `climb` (up and down, the left stick pulled and pushed) and `slide` (left and right, the
/// right stick), with which a plane turns too. Players can bind them anew.
class DriverInput final {
public:
    /// Returns `nullptr` when the actions cannot be made.
    [[nodiscard]] static std::unique_ptr<DriverInput> create();

    /// Takes in the events since the last call, once a frame.
    void update(std::span<const Junk::Platform::Event> events);

    /// Has the player drive or fly a vehicle of `style` from now on; one on the road at first.
    void setStyle(Vehicles::BodyStyle style) noexcept;

    /// Adds what a player does with controls that the platform does not know, such as those of a page, until the next
    /// call. All but the brake count.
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
    Junk::Input::ActionId m_power{};
    Junk::Input::ActionId m_turn{};
    Junk::Input::ActionId m_climb{};
    Junk::Input::ActionId m_slide{};
    Vehicles::BodyStyle m_style = Vehicles::BodyStyle::SALOON;
    Controls m_extra{};
};

}  // namespace MakersDozen::Driving
