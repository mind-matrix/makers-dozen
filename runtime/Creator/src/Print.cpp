#include "MakersDozen/Creator/Print.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Choices.h"
#include "MakersDozen/Creator/ColourImage.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec4;

struct PrintNumber {
    std::string_view m_name{};
    float Print::*m_member = nullptr;
    float m_least = 0.0f;
    float m_most = 1.0f;
};

constexpr std::array NUMBERS{
    PrintNumber{"Across", &Print::m_across, -0.4f, 0.4f},
    PrintNumber{"Down", &Print::m_down, -0.5f, 0.6f},
    PrintNumber{"Size", &Print::m_size, 0.005f, 0.8f},
    PrintNumber{"Turn", &Print::m_turn, -180.0f, 180.0f},
    PrintNumber{"Opacity", &Print::m_opacity, 0.0f, 1.0f},
};

constexpr double MOST_PICTURE = 4294967295.0;

}  // namespace

bool setPrintValue(Print& print, std::string_view name, double value) noexcept {
    const auto number = std::ranges::find(NUMBERS, name, &PrintNumber::m_name);
    if (number != NUMBERS.end()) {
        print.*(number->m_member) = std::clamp(static_cast<float>(value), number->m_least, number->m_most);
    } else if (name.empty()) {
        print.m_number = static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, MOST_PICTURE));
    } else if (name == "Colour") {
        print.m_colour = colourOf(value);
    } else if (name == "Mirrored") {
        print.m_isMirrored = value > 0.5;
    } else {
        return false;
    }
    return true;
}

PrintPaint paintFor(const Print& print, float place, float shape) noexcept {
    const float turn = print.m_turn * std::numbers::pi_v<float> / 180.0f;
    const float across = std::min(shape, 1.0f);
    return {
        .m_colour = Vec4::fromVec3(linearColour(print.m_colour), print.m_opacity),
        .m_lies = {print.m_across, print.m_down, print.m_size, place},
        .m_turn = {
            std::cos(turn), std::sin(turn), print.m_isMirrored ? -across : across, shape > 1.0f ? 1.0f / shape : 1.0f}};
}

}  // namespace MakersDozen::Creator
