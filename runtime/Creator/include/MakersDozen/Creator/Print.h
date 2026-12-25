#pragma once

#include <cstdint>
#include <string_view>

#include "Junk/Core/Vec4.h"

namespace MakersDozen::Creator {

/// A picture that lies on something, such as cloth or skin, printed over what is there already.
struct Print {
    /// Which picture: `CharacterModel` reads it from the file `pictures/<m_number>`. 0 for none.
    std::uint32_t m_number = 0;
    /// From the middle of the place it lies on to the middle of the picture: to the right as seen from outside, and
    /// down, in metres.
    float m_across = 0.0f;
    float m_down = 0.0f;
    /// The longer side of the picture, in metres.
    float m_size = 0.24f;
    /// Clockwise, in degrees.
    float m_turn = 0.0f;
    /// What light the picture takes away, as 0xRRGGBB encoded as sRGB: the colour of what is white in it.
    std::uint32_t m_colour = 0xFFFFFF;
    /// How much of what is under the picture it hides.
    float m_opacity = 1.0f;
    bool m_isMirrored = false;

    friend bool operator==(const Print&, const Print&) = default;
};

/// Sets what `name` names in `print` to `value`, brought into its range: the picture's number (an empty name), or its
/// `Across`, `Down`, `Size`, `Turn`, `Colour`, `Opacity` or `Mirrored`. Returns `false`, changing nothing, for another
/// name. Precondition: `value` is finite.
[[nodiscard]] bool setPrintValue(Print& print, std::string_view name, double value) noexcept;

/// How a print is drawn, laid out as `PrintPaint` of `Print.slang`.
struct PrintPaint {
    /// rgb: its colour, linear. a: its opacity.
    Junk::Core::Vec4 m_colour{};
    /// xy: its middle from the middle of its place, in metres. z: its longer side. w: which place it lies on.
    Junk::Core::Vec4 m_lies{};
    /// xy: the cosine and sine of its turn. zw: how wide and high it is, as shares of its longer side; less than 0
    /// across for one that is mirrored.
    Junk::Core::Vec4 m_turn{};
};

/// How to draw `print` on the place that counts as `place`. `shape` is the width of its picture over the height.
[[nodiscard]] PrintPaint paintFor(const Print& print, float place, float shape) noexcept;

}  // namespace MakersDozen::Creator
