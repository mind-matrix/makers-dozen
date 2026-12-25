#include "MakersDozen/Creator/GarmentDesign.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Choices.h"

namespace MakersDozen::Creator {

namespace {

using D = GarmentDesign;
using P = ClothPicture;

constexpr std::array NUMBERS{
    DesignNumber{"PatternSize", &D::m_patternSize, 0.0f, 1.0f},
    DesignNumber{"Looseness", &D::m_looseness, -1.0f, 1.0f},
};

struct NamedColour {
    std::string_view m_name{};
    std::uint32_t D::*m_member = nullptr;
};

constexpr std::array COLOURS{
    NamedColour{"Colour", &D::m_colour},
    NamedColour{"PatternColour", &D::m_patternColour},
    NamedColour{"TrimColour", &D::m_trimColour},
    NamedColour{"UnderColour", &D::m_underColour},
};

struct PictureNumber {
    std::string_view m_name{};
    float P::*m_member = nullptr;
    float m_least = 0.0f;
    float m_most = 1.0f;
};

constexpr std::array PICTURE_NUMBERS{
    PictureNumber{"Across", &P::m_across, -0.3f, 0.3f},
    PictureNumber{"Down", &P::m_down, -0.3f, 0.6f},
    PictureNumber{"Size", &P::m_size, 0.02f, 0.8f},
    PictureNumber{"Turn", &P::m_turn, -180.0f, 180.0f},
};

constexpr std::string_view PICTURE = "Picture";
constexpr double MOST_PICTURE = 4294967295.0;

bool setPictureValue(ClothPicture& picture, std::string_view name, double value) noexcept {
    const auto number = std::ranges::find(PICTURE_NUMBERS, name, &PictureNumber::m_name);
    if (number != PICTURE_NUMBERS.end()) {
        picture.*(number->m_member) = std::clamp(static_cast<float>(value), number->m_least, number->m_most);
    } else if (name.empty()) {
        picture.m_number = static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, MOST_PICTURE));
    } else if (name == "Place") {
        picture.m_place = choiceOf<PicturePlace>(value);
    } else {
        return false;
    }
    return true;
}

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
    if (name.starts_with(PICTURE) && name.size() > PICTURE.size()) {
        const auto index = static_cast<std::size_t>(name[PICTURE.size()] - '1');
        return index < design.m_pictures.size() &&
               setPictureValue(design.m_pictures[index], name.substr(PICTURE.size() + 1), value);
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
