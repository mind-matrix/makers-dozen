#pragma once

#include <cstdint>
#include <string_view>

#include "MakersDozen/Creator/Print.h"

namespace MakersDozen::Creator {

/// A part of the skin that marks lie on. A mark that is not moved lies in the middle of it. Left and right are the
/// character's own; the middle of an arm or a leg faces outwards.
enum class SkinPlace : std::uint32_t {
    FOREHEAD,
    LEFT_CHEEK,
    RIGHT_CHEEK,
    NAPE,
    LEFT_NECK,
    RIGHT_NECK,
    CHEST,
    BELLY,
    UPPER_BACK,
    LOWER_BACK,
    LEFT_UPPER_ARM,
    RIGHT_UPPER_ARM,
    LEFT_FOREARM,
    RIGHT_FOREARM,
    LEFT_HAND,
    RIGHT_HAND,
    LEFT_THIGH,
    RIGHT_THIGH,
    LEFT_CALF,
    RIGHT_CALF,
    LEFT_FOOT,
    RIGHT_FOOT,
    COUNT,
};

/// What left a scar. The number of a scar's print, 0 being none.
enum class ScarKind : std::uint32_t {
    NONE,
    CUT,
    /// A straight cut with the marks of its stitches.
    SURGERY,
    /// A ragged tear.
    TEAR,
    /// A cut that has healed into a thick raised band.
    KELOID,
    /// Four cuts side by side.
    CLAW,
    BURN,
    /// A round hole that has closed.
    PUNCTURE,
    /// Small pits, as acne and pox leave them.
    PITS,
    COUNT,
};

/// The colour of tattoo ink that is black, as `Print::m_colour`.
inline constexpr std::uint32_t BLACK_INK = 0x14161A;

/// Something in the skin that stays: a tattoo, whose print is a picture, or a scar, whose print is a `ScarKind`.
struct SkinMark {
    Print m_print{.m_size = 0.10f, .m_colour = BLACK_INK};
    SkinPlace m_place = SkinPlace::CHEST;
    /// From 0, fresh, to 1: ink fades, turns blue and spreads; a scar turns from red to pale.
    float m_age = 0.35f;
    /// How wide a scar is for its length, from 0 to 1. Tattoos take no notice of it.
    float m_width = 0.4f;
    /// What tells a scar from others of its kind, from 0 to 1. Close numbers are not alike.
    float m_pattern = 0.5f;

    friend bool operator==(const SkinMark&, const SkinMark&) = default;
};

/// Sets what `name` names in `mark` to `value`, brought into its range: its `Place`, as the value of a `SkinPlace`, its
/// `Age`, `Width` or `Pattern`, or what `setPrintValue` names. Returns `false`, changing nothing, for another name.
/// Precondition: `value` is finite.
[[nodiscard]] bool setMarkValue(SkinMark& mark, std::string_view name, double value) noexcept;

}  // namespace MakersDozen::Creator
