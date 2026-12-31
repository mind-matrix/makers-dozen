#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace MakersDozen::CharacterCreator {

/// A weapon and the moves with it, which `ItemStage` performs. One without `m_raise` strikes what is close.
struct Weapon {
    std::string_view m_name{};
    std::string_view m_pick{};
    std::string_view m_draw{};
    std::string_view m_stow{};
    std::string_view m_raise{};
    std::string_view m_strike{};
    std::string_view m_lower{};
    /// The place on it that points along +Z at what is shot at, or the end of its blade.
    std::string_view m_mark{};

    [[nodiscard]] constexpr bool shoots() const noexcept {
        return !m_raise.empty();
    }
};

/// The weapons there are.
[[nodiscard]] std::span<const Weapon> weapons() noexcept;

/// What the player wants done with a weapon.
struct WeaponWish {
    /// Picks it up, or takes it out. Counts once.
    bool m_uses = false;
    /// Puts it away, or takes it out. Counts once.
    bool m_stows = false;
    /// Aims for as long as it is set.
    bool m_aims = false;
    /// Shoots or strikes, again and again for as long as it is set.
    bool m_strikes = false;
};

/// What a weapon and its character are in the middle of.
struct WeaponSituation {
    /// Whether the weapon can be seen and used yet.
    bool m_isOut = false;
    /// Whether the character is near enough to where the weapon lies to walk up to it.
    bool m_isNear = false;
    /// Whether the character has walked up to it, or cannot get there.
    bool m_isThere = false;
    bool m_isLost = false;
    /// Whether a move with the weapon is not over yet.
    bool m_isMoving = false;
    /// Whether the character needs its hands for something else, such as to climb.
    bool m_climbs = false;
};

enum class WeaponState : std::uint8_t {
    LIES,
    /// The character walks up to it.
    FETCHED,
    HELD,
    /// The character aims with it.
    RAISED,
    STOWED,
};

/// Decides what a character does with a weapon next.
class WeaponHandling final {
public:
    /// For how long, in seconds, a character still aims after a shot when the player does not aim.
    static constexpr float STAYS_RAISED = 1.4f;

    explicit WeaponHandling(const Weapon& weapon) noexcept;

    /// Goes on by `seconds`. Returns the move to perform now, or nothing. The state is the one after that move.
    [[nodiscard]] std::string_view advance(const WeaponWish& wish, const WeaponSituation& situation, float seconds);
    /// Has the character leave the weapon where it lies.
    void leave() noexcept;

    [[nodiscard]] const Weapon& weapon() const noexcept;
    [[nodiscard]] WeaponState state() const noexcept;

private:
    const Weapon* m_weapon;
    WeaponState m_state = WeaponState::LIES;
    /// Whether a shot or stroke is still to come, and how long ago the last one was asked for, in seconds.
    bool m_strikes = false;
    float m_rests = 0.0f;
    /// Whether what the player asked for once is still to be done.
    bool m_uses = false;
    bool m_stows = false;
};

}  // namespace MakersDozen::CharacterCreator
