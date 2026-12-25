#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "MakersDozen/Creator/Print.h"

namespace MakersDozen::Creator {

/// What a garment is made of: how it shines, how its threads look from close up, and how it moves.
enum class Fabric : std::uint32_t {
    COTTON,
    LINEN,
    DENIM,
    WOOL,
    KNIT,
    SILK,
    LEATHER,
    FLEECE,
    TECHNICAL,
    COUNT,
};

/// What is printed on a garment or woven into it.
enum class ClothPattern : std::uint32_t {
    PLAIN,
    /// Stripes along the body and the limbs.
    STRIPES,
    /// Stripes around them.
    HOOPS,
    GINGHAM,
    TARTAN,
    DOTS,
    HERRINGBONE,
    CAMOUFLAGE,
    /// From one colour at the top to the other at the bottom.
    FADE,
    ARGYLE,
    HOUNDSTOOTH,
    CHEVRON,
    LEOPARD,
    COUNT,
};

/// Where on a garment a picture lies. As `Place` in `training/creator_export/panels.py`.
enum class PicturePlace : std::uint32_t {
    FRONT,
    BACK,
    LEFT_SLEEVE,
    RIGHT_SLEEVE,
    LEFT_LEG,
    RIGHT_LEG,
    COUNT,
};

/// A picture on a garment.
struct ClothPicture {
    PicturePlace m_place = PicturePlace::FRONT;
    Print m_print{};

    friend bool operator==(const ClothPicture&, const ClothPicture&) = default;
};

/// How a garment of any cut is made: its cloth, colours, pictures and fit. Colours are 0xRRGGBB, encoded as sRGB.
struct GarmentDesign {
    static constexpr std::size_t PICTURES = 8;

    Fabric m_fabric = Fabric::COTTON;
    ClothPattern m_pattern = ClothPattern::PLAIN;
    /// From fine to large.
    float m_patternSize = 0.5f;
    /// Clockwise, in degrees.
    float m_patternTurn = 0.0f;
    std::uint32_t m_colour = 0x4A5560;
    std::uint32_t m_patternColour = 0xD9D8D3;
    /// Of collars, ribbing, waistbands and buttons.
    std::uint32_t m_trimColour = 0x4A5560;
    /// Of the cloth of the sleeves.
    std::uint32_t m_sleeveColour = 0x4A5560;
    /// From -1, close to the skin, to 1, wide.
    float m_looseness = 0.0f;
    /// From -1, dull, to 1, glossy.
    float m_shine = 0.0f;
    /// How far the cloth has worn off where it rubs.
    float m_wear = 0.0f;
    /// Each lies over the ones before.
    std::array<ClothPicture, PICTURES> m_pictures{};

    friend bool operator==(const GarmentDesign&, const GarmentDesign&) = default;
};

/// A number of a design an application can offer to change.
struct DesignNumber {
    std::string_view m_name{};
    float GarmentDesign::*m_member = nullptr;
    float m_least = 0.0f;
    float m_most = 1.0f;
};

/// Every number of a design, by name.
[[nodiscard]] std::span<const DesignNumber> designNumbers() noexcept;

/// Sets what `name` names in `design` to `value`, brought into its range: a number (`designNumbers`); a choice as the
/// value of its enumerator (`Fabric`, `Pattern`); a colour as 0xRRGGBB (`Colour`, `PatternColour`, `TrimColour`,
/// `SleeveColour`); or of a picture its number (`Picture1` and on), its `Place` (such as `Picture1Place`) and what
/// `setPrintValue` names. Returns `false`, changing nothing, for another name or a value that is not finite.
[[nodiscard]] bool setDesignValue(GarmentDesign& design, std::string_view name, double value) noexcept;

/// Whether `a` and `b` look the same on a garment that is only cut wider or closer.
[[nodiscard]] bool samePaint(const GarmentDesign& a, const GarmentDesign& b) noexcept;

}  // namespace MakersDozen::Creator
