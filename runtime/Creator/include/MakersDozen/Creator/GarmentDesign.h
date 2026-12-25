#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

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
    /// Which picture: `CharacterModel` reads it from the file `pictures/<m_number>`. 0 for none.
    std::uint32_t m_number = 0;
    PicturePlace m_place = PicturePlace::FRONT;
    /// From the middle of the place to the middle of the picture: to the right as seen from outside, and down, in
    /// metres.
    float m_across = 0.0f;
    float m_down = 0.0f;
    /// The longer side of the picture, in metres.
    float m_size = 0.24f;
    /// Clockwise, in degrees.
    float m_turn = 0.0f;

    friend bool operator==(const ClothPicture&, const ClothPicture&) = default;
};

/// How a garment of any cut is made: its cloth, colours, pictures and fit. Colours are 0xRRGGBB, encoded as sRGB.
struct GarmentDesign {
    static constexpr std::size_t PICTURES = 3;

    Fabric m_fabric = Fabric::COTTON;
    ClothPattern m_pattern = ClothPattern::PLAIN;
    /// From fine to large.
    float m_patternSize = 0.5f;
    std::uint32_t m_colour = 0x4A5560;
    std::uint32_t m_patternColour = 0xD9D8D3;
    /// Of collars, ribbing, waistbands, buttons and ties.
    std::uint32_t m_trimColour = 0x4A5560;
    /// Of the shirt worn under an open jacket.
    std::uint32_t m_underColour = 0xD9D8D3;
    /// From -1, close to the skin, to 1, wide.
    float m_looseness = 0.0f;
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
/// `UnderColour`); or a picture's number (`Picture1` and on) and the `Place`, `Across`, `Down`, `Size` and `Turn` of
/// it (such as `Picture1Place`). Returns `false`, changing nothing, for another name or a value that is not finite.
[[nodiscard]] bool setDesignValue(GarmentDesign& design, std::string_view name, double value) noexcept;

/// Whether `a` and `b` look the same on a garment that is only cut wider or closer.
[[nodiscard]] bool samePaint(const GarmentDesign& a, const GarmentDesign& b) noexcept;

}  // namespace MakersDozen::Creator
