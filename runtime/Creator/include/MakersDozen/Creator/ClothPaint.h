#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/GarmentDesign.h"

namespace MakersDozen::Creator {

/// What a garment is painted from, laid out as the uniforms of `ClothCanvas.slang`. Colours are linear.
struct ClothPaint {
    /// rgb: the cloth's colour. a: how wide the texture is, in metres.
    Junk::Core::Vec4 m_colour{};
    /// rgb: the pattern's colour. a: which `ClothPattern` it is.
    Junk::Core::Vec4 m_pattern{};
    /// rgb: the colour of collars, ribbing and buttons. a: after how many metres the pattern repeats.
    Junk::Core::Vec4 m_trim{};
    /// rgb: the colour of what is worn under the garment. a: how pale the cloth gets where it has worn off.
    Junk::Core::Vec4 m_under{};
    /// xy: the middle of a picture from the middle of its place, in metres. z: its longer side. w: its `PicturePlace`,
    /// or -1 for none.
    std::array<Junk::Core::Vec4, GarmentDesign::PICTURES> m_pictures{};
    /// xy: the cosine and sine of its turn. zw: how wide and high it is, as shares of its longer side.
    std::array<Junk::Core::Vec4, GarmentDesign::PICTURES> m_turns{};
    /// Each of the garment's panels. xy: `GarmentPanels::Panel::m_origin`. z: its place.
    std::array<Junk::Core::Vec4, MOST_PANELS> m_panels{};
};

/// After how many metres the pattern of `design` repeats.
[[nodiscard]] float patternRepeat(const GarmentDesign& design) noexcept;

/// The paint for a garment of `panels` made after `design`. `shapes` are the width over the height of each picture, 0
/// for one that is not there.
[[nodiscard]] ClothPaint paintFor(
    const GarmentDesign& design,
    const GarmentPanels& panels,
    std::span<const float, GarmentDesign::PICTURES> shapes);

}  // namespace MakersDozen::Creator
