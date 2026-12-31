#include "WeaponHandling.h"

#include <array>
#include <utility>

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::array WEAPONS{
    Weapon{
        .m_name = "sword",
        .m_pick = "swordPick",
        .m_draw = "swordDraw",
        .m_stow = "swordSheathe",
        .m_strike = "swordSwing",
        .m_mark = "point"},
    Weapon{
        .m_name = "pistol",
        .m_pick = "pistolPick",
        .m_draw = "pistolDraw",
        .m_stow = "pistolHolster",
        .m_raise = "pistolRaise",
        .m_strike = "pistolFire",
        .m_lower = "pistolLower",
        .m_mark = "muzzle"},
    Weapon{
        .m_name = "rifle",
        .m_pick = "riflePick",
        .m_draw = "rifleTake",
        .m_stow = "rifleSling",
        .m_raise = "rifleRaise",
        .m_strike = "rifleFire",
        .m_lower = "rifleLower",
        .m_mark = "muzzle"},
};

}  // namespace

std::span<const Weapon> weapons() noexcept {
    return WEAPONS;
}

WeaponHandling::WeaponHandling(const Weapon& weapon) noexcept : m_weapon(&weapon) {
}

std::string_view WeaponHandling::advance(const WeaponWish& wish, const WeaponSituation& situation, float seconds) {
    const bool isInHand = m_state == WeaponState::HELD || m_state == WeaponState::RAISED;
    m_strikes = m_strikes || (wish.m_strikes && (isInHand || m_state == WeaponState::STOWED));
    m_uses = m_uses || wish.m_uses;
    m_stows = m_stows || wish.m_stows;
    if (!situation.m_isOut || situation.m_isMoving || situation.m_climbs) {
        return {};
    }
    const bool uses = std::exchange(m_uses, false);
    const bool stows = std::exchange(m_stows, false);
    const bool wantsIt = wish.m_aims || m_strikes;
    switch (m_state) {
        case WeaponState::LIES:
            if (uses && situation.m_isNear) {
                m_state = WeaponState::FETCHED;
            }
            return {};
        case WeaponState::FETCHED:
            if (situation.m_isThere) {
                m_state = WeaponState::HELD;
                return m_weapon->m_pick;
            }
            if (situation.m_isLost) {
                m_state = WeaponState::LIES;
            }
            return {};
        case WeaponState::HELD:
            if (stows) {
                m_strikes = false;
                m_state = WeaponState::STOWED;
                return m_weapon->m_stow;
            }
            if (m_weapon->shoots() && wantsIt) {
                m_rests = 0.0f;
                m_state = WeaponState::RAISED;
                return m_weapon->m_raise;
            }
            return !m_weapon->shoots() && std::exchange(m_strikes, false) ? m_weapon->m_strike : std::string_view{};
        case WeaponState::RAISED:
            if (std::exchange(m_strikes, false)) {
                m_rests = 0.0f;
                return m_weapon->m_strike;
            }
            m_rests = wish.m_aims ? 0.0f : m_rests + seconds;
            m_stows = stows;
            if (stows || m_rests > STAYS_RAISED) {
                m_state = WeaponState::HELD;
                return m_weapon->m_lower;
            }
            return {};
        case WeaponState::STOWED:
            if (uses || stows || wantsIt) {
                m_state = WeaponState::HELD;
                return m_weapon->m_draw;
            }
            return {};
    }
    return {};
}

void WeaponHandling::leave() noexcept {
    if (m_state == WeaponState::FETCHED) {
        m_state = WeaponState::LIES;
    }
}

const Weapon& WeaponHandling::weapon() const noexcept {
    return *m_weapon;
}

WeaponState WeaponHandling::state() const noexcept {
    return m_state;
}

}  // namespace MakersDozen::CharacterCreator
