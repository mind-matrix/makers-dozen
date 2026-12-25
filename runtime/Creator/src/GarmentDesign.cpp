#include "MakersDozen/Creator/GarmentDesign.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Choices.h"

namespace MakersDozen::Creator {

namespace {

using D = GarmentDesign;

constexpr std::array NUMBERS{
    DesignNumber{"PatternSize", &D::m_patternSize, 0.0f, 1.0f},
    DesignNumber{"PatternTurn", &D::m_patternTurn, -90.0f, 90.0f},
    DesignNumber{"Looseness", &D::m_looseness, -1.0f, 1.0f},
    DesignNumber{"Shine", &D::m_shine, -1.0f, 1.0f},
    DesignNumber{"Wear", &D::m_wear, 0.0f, 1.0f},
};

struct NamedColour {
    std::string_view m_name{};
    std::uint32_t D::*m_member = nullptr;
};

constexpr std::array COLOURS{
    NamedColour{"Colour", &D::m_colour},
    NamedColour{"PatternColour", &D::m_patternColour},
    NamedColour{"TrimColour", &D::m_trimColour},
    NamedColour{"SleeveColour", &D::m_sleeveColour},
};

constexpr std::string_view PICTURE = "Picture";

}  // namespace

std::span<const DesignNumber> designNumbers() noexcept {
    return NUMBERS;
}

bool setDesignValue(GarmentDesign& design, std::string_view name, double value) noexcept {
    if (!std::isfinite(value)) {
        return false;
    }
    if (const auto number = std::ranges::find(NUMBERS, name, &DesignNumber::m_name); number != NUMBERS.end()) {
        design.*(number->m_member) = std::clamp(static_cast<float>(value), number->m_least, number->m_most);
        return true;
    }
    if (const auto colour = std::ranges::find(COLOURS, name, &NamedColour::m_name); colour != COLOURS.end()) {
        design.*(colour->m_member) = colourOf(value);
        return true;
    }
    if (const auto numbered = numberedName(name, PICTURE, design.m_pictures.size()); numbered.has_value()) {
        ClothPicture& picture = design.m_pictures[numbered->m_index];
        if (numbered->m_part == "Place") {
            picture.m_place = choiceOf<PicturePlace>(value);
            return true;
        }
        return setPrintValue(picture.m_print, numbered->m_part, value);
    }
    if (name == "Fabric") {
        design.m_fabric = choiceOf<Fabric>(value);
        return true;
    }
    if (name == "Pattern") {
        design.m_pattern = choiceOf<ClothPattern>(value);
        return true;
    }
    return false;
}

bool samePaint(const GarmentDesign& a, const GarmentDesign& b) noexcept {
    GarmentDesign cutAlike = a;
    cutAlike.m_looseness = b.m_looseness;
    return cutAlike == b;
}

}  // namespace MakersDozen::Creator
