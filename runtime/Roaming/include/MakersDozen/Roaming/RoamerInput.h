#pragma once

#include <memory>
#include <span>

#include "Junk/Core/Vec2.h"
#include "Junk/Input/ActionMap.h"
#include "Junk/Platform/Event.h"
#include "MakersDozen/Roaming/Roamer.h"

namespace MakersDozen::Roaming {

/// What a player does to steer a character on foot.
struct RoamControls {
    /// Where to, seen by the player: x to the right, y away. No longer than 1.
    Junk::Core::Vec2 m_way{};
    /// How quickly to look elsewhere, to the right and up, as shares of the most.
    Junk::Core::Vec2 m_look{};
    bool m_runs = false;
    bool m_crouches = false;
    bool m_jumps = false;
};

/// Turns what a player does with a keyboard, a gamepad or controls on a screen into what is wanted of a `Roamer`. The
/// actions are `ahead` (W and S, up and down, the left stick), `aside` (D and A, right and left, the left stick),
/// `lookUp` and `lookAside` (the right stick), `run` (the shift key, the right shoulder button), `crouch` (C, the
/// button on the right) and `jump` (the space bar, the lower button). Players can bind them anew.
class RoamerInput final {
public:
    /// Returns `nullptr` when the actions cannot be made.
    [[nodiscard]] static std::unique_ptr<RoamerInput> create();

    /// Takes in the events since the last call, once a frame.
    void update(std::span<const Junk::Platform::Event> events);

    /// Adds what a player does with controls that the platform does not know, such as those of a page, until the next
    /// call.
    void setExtra(const RoamControls& extra) noexcept;

    /// What the player does now. A stick, or the way of controls on a screen, has the character run when it is pushed
    /// nearly all the way.
    [[nodiscard]] RoamControls controls() const;

    /// What that means for a character that the player looks at from behind along `heading`, in radians to the left of
    /// +Z.
    [[nodiscard]] RoamWish wish(float heading) const;

    /// The actions, to be bound to other keys or read with others that a game adds.
    [[nodiscard]] Junk::Input::ActionMap& actions() noexcept;

private:
    RoamerInput() = default;

    [[nodiscard]] bool bindUsual();

    Junk::Input::ActionMap m_actions;
    /// The keys and the stick apart, because a key is always pushed all the way.
    Junk::Input::ActionId m_ahead{};
    Junk::Input::ActionId m_aside{};
    Junk::Input::ActionId m_stickAhead{};
    Junk::Input::ActionId m_stickAside{};
    Junk::Input::ActionId m_lookUp{};
    Junk::Input::ActionId m_lookAside{};
    Junk::Input::ActionId m_run{};
    Junk::Input::ActionId m_crouch{};
    Junk::Input::ActionId m_jump{};
    RoamControls m_extra{};
};

}  // namespace MakersDozen::Roaming
