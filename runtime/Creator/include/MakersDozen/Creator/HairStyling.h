#pragma once

#include <cstdint>
#include <string_view>

#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Creator {

/// Which way a style's hair is combed before it falls.
enum class Combing : std::uint32_t {
    OUTWARD,
    FORWARD,
    PARTED,
    BACK,
    TIED,
};

/// A length that depends on how long the hair is worn: at the shortest and at the longest.
struct LengthRange {
    float m_shortest = 0.0f;
    float m_longest = 0.0f;

    [[nodiscard]] float at(float amount) const noexcept {
        return m_shortest + (m_longest - m_shortest) * amount;
    }
};

/// How a style is cut, combed and curled. Lengths are in metres on the template's head.
struct HairStyling {
    Combing m_combing = Combing::OUTWARD;
    /// The share of the scalp's follicles that are drawn, and how many points each strand has at the most.
    float m_share = 1.0f;
    std::uint32_t m_points = 8;
    float m_width = 0.00012f;
    LengthRange m_top{};
    LengthRange m_sides{};
    /// By how much the top gets shorter towards the back of the head.
    float m_shorterBehind = 0.0f;
    /// How high above the eyes hair is cut off, whatever its length; negative for below.
    LengthRange m_cut{-10.0f, -10.0f};
    /// Where the parting is, as a share of the head's half width.
    float m_parting = 0.0f;
    /// How much of the length, volume and lift of the top the hair on the narrow side of the parting has.
    float m_narrowSide = 1.0f;
    /// How strongly the comb and the hair's weight bend a strand, per metre.
    float m_combStrength = 40.0f;
    float m_combReach = 0.08f;
    float m_weight = 20.0f;
    /// How strongly the comb may lift hair off the skin, as a share of its pull.
    float m_lift = 0.12f;
    /// How strongly hair that leaves the skull is drawn back to it, per metre.
    float m_hold = 34.0f;
    /// How far the outermost hair stands off the scalp.
    float m_volume = 0.008f;
    /// How much of that volume is gone at the temples.
    float m_tucked = 0.0f;
    std::uint32_t m_locks = 400;
    float m_gather = 0.6f;
    /// The radius and the length of one turn of a wave or a curl.
    float m_curlRadius = 0.0f;
    float m_curlPitch = 0.1f;
    /// Whether the hair turns around itself rather than swings from side to side.
    bool m_coils = false;
    /// How far single strands stray at their tips.
    float m_stray = 0.002f;
    /// By how much of its length a strand may end short of the cut, so that locks taper off.
    float m_uneven = 0.0f;
    float m_stiffness = 0.6f;
    float m_roughness = 0.34f;
};

/// How `style` is cut, combed and curled. A bald head has a share of 0.
[[nodiscard]] HairStyling stylingOf(HairStyle style);

/// The name of the file in `data/creator/hair` that holds `style`, without its extension; empty for a bald head.
[[nodiscard]] std::string_view hairFile(HairStyle style) noexcept;

}  // namespace MakersDozen::Creator
