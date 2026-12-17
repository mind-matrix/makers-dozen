#include "CreatorChoices.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Ui2d/Layout.h"
#include "MakersDozen/Character/ShapeComponents.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::string_view PACK_EXTENSION = ".junk";
constexpr float PERCENT = 100.0f;

}  // namespace

std::optional<std::string> variantPackPath(
    const Character::CreatorKitComponent& kit,
    const Character::CreatorPick& pick) {
    const std::optional<std::size_t> variant = Character::creatorVariant(kit, pick);
    if (!variant.has_value()) {
        return std::nullopt;
    }
    return kit.m_variants[*variant] + std::string(PACK_EXTENSION);
}

std::string variantDescription(const Character::CreatorKitComponent& kit, const Character::CreatorPick& pick) {
    std::string text;
    const auto append = [&text](const std::vector<std::string>& labels, std::size_t index) {
        if (index < labels.size()) {
            text += (text.empty() ? "" : ", ") + labels[index];
        }
    };
    append(kit.m_skinTintLabels, pick.m_skinTint);
    append(kit.m_outfitLabels, pick.m_outfit);
    append(kit.m_hairStyleLabels, pick.m_hairStyle);
    return text;
}

float sliderValueAt(const Junk::Ui2d::PixelRect& bar, float x) noexcept {
    if (!(bar.m_width > 0.0f) || std::isnan(x)) {
        return 0.0f;
    }
    return std::clamp((x - bar.m_x) / bar.m_width, 0.0f, 1.0f);
}

float steppedValue(float value, int steps) noexcept {
    return std::clamp(value + static_cast<float>(steps) * SLIDER_STEP, 0.0f, 1.0f);
}

ViewArea viewAreaBeside(const Junk::Ui2d::PixelRect& panel, Junk::Core::Vec2 pictureSize) noexcept {
    if (!(panel.m_width > 0.0f && panel.m_height > 0.0f && pictureSize.x > 0.0f && pictureSize.y > 0.0f)) {
        return ViewArea{};
    }
    if (panel.m_height > panel.m_width) {
        const float width = std::clamp(panel.m_x, 0.0f, pictureSize.x) / pictureSize.x;
        return width > 0.0f ? ViewArea{.m_centre = {width - 1.0f, 0.0f}, .m_size = {width, 1.0f}} : ViewArea{};
    }
    const float height = std::clamp(panel.m_y, 0.0f, pictureSize.y) / pictureSize.y;
    return height > 0.0f ? ViewArea{.m_centre = {0.0f, 1.0f - height}, .m_size = {1.0f, height}} : ViewArea{};
}

std::string displayName(std::string_view name) {
    std::string text(name);
    std::ranges::replace(text, '_', ' ');
    std::ranges::replace(text, '-', ' ');
    if (!text.empty()) {
        text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
    }
    return text;
}

std::string sliderCaption(std::string_view parameter, float value) {
    const auto percent = static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * PERCENT));
    return displayName(parameter) + " " + std::to_string(percent) + "%";
}

}  // namespace MakersDozen::CharacterCreator
