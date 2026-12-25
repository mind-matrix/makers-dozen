#include "MakersDozen/Creator/SkinMark.h"

#include <algorithm>

#include "Choices.h"

namespace MakersDozen::Creator {

bool setMarkValue(SkinMark& mark, std::string_view name, double value) noexcept {
    if (name == "Place") {
        mark.m_place = choiceOf<SkinPlace>(value);
    } else if (name == "Age") {
        mark.m_age = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    } else if (name == "Width") {
        mark.m_width = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    } else if (name == "Pattern") {
        mark.m_pattern = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
    } else {
        return setPrintValue(mark.m_print, name, value);
    }
    return true;
}

}  // namespace MakersDozen::Creator
