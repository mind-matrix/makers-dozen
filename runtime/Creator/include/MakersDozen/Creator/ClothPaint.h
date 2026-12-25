#pragma once

#include <array>
#include <cstddef>

#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/GarmentDesign.h"
#include "MakersDozen/Creator/Print.h"

namespace MakersDozen::Creator {

/// What a garment is painted from, laid out as the uniforms of `ClothCanvas.slang`. Colours are linear.
struct ClothPaint {
    /// rgb: the cloth's colour. a: how wide the texture is, in metres.
    Junk::Core::Vec4 m_colour{};
    /// rgb: the pattern's colour. a: which `ClothPattern` it is.
    Junk::Core::Vec4 m_pattern{};
    /// rgb: the colour of collars, ribbing and buttons. a: after how many metres the pattern repeats.
    Junk::Core::Vec4 m_trim{};
    /// rgb: the colour of the sleeves. a: how pale the cloth gets where it has worn off.
    Junk::Core::Vec4 m_sleeves{};
    /// xy: the cosine and sine of the pattern's turn.
    Junk::Core::Vec4 m_turn{};
    /// Each of the garment's panels. xy: `GarmentPanels::Panel::m_origin`. z: its place.
    std::array<Junk::Core::Vec4, MOST_PANELS> m_panels{};
};

/// What a picture on a garment is printed from, laid out as the uniforms of `ClothPrint.slang`.
struct ClothPrintPaint {
    PrintPaint m_print{};
    /// x: how wide the texture is, in metres. y: how pale the cloth gets where it has worn off.
    Junk::Core::Vec4 m_cloth{};
    /// As `ClothPaint::m_panels`.
    std::array<Junk::Core::Vec4, MOST_PANELS> m_panels{};
};

/// After how many metres the pattern of `design` repeats.
[[nodiscard]] float patternRepeat(const GarmentDesign& design) noexcept;

/// The paint for a garment of `panels` made after `design`, without its pictures.
[[nodiscard]] ClothPaint paintFor(const GarmentDesign& design, const GarmentPanels& panels);

/// The paint for `picture` on a garment of `panels` made after `design`. `shape` is the picture's width over its
/// height.
[[nodiscard]] ClothPrintPaint
paintFor(const ClothPicture& picture, const GarmentDesign& design, const GarmentPanels& panels, float shape);

}  // namespace MakersDozen::Creator
