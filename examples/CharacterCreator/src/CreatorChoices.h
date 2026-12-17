#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "Junk/Core/Vec2.h"
#include "Junk/Ui2d/Layout.h"
#include "MakersDozen/Character/ShapeComponents.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {

/// How far one press of a shape slider's minus or plus button moves its value.
inline constexpr float SLIDER_STEP = 0.05f;

/// What the user has picked, kept while the character's pack is swapped for another variant: a skin tint, an outfit
/// and a hair style, as indices into the character's `Character::CreatorKitComponent`, the clip playing, by name, and
/// the value of each body shape parameter the user has moved, by name.
struct CreatorChoices {
    Character::CreatorPick m_pick{};
    std::string m_clip{};
    std::map<std::string, float, std::less<>> m_shape{};
};

/// The pack of the character of `kit` wearing `pick`'s outfit, which shows its skin tint and hair style in place: the
/// character's name with `.junk` appended, or `std::nullopt` when the kit has no such choice (see
/// `Character::creatorVariant`).
[[nodiscard]] std::optional<std::string> variantPackPath(
    const Character::CreatorKitComponent& kit,
    const Character::CreatorPick& pick);

/// What the loading message says of `pick`: the labels of its skin tint, outfit and hair style that `kit` has, joined
/// by commas.
[[nodiscard]] std::string variantDescription(
    const Character::CreatorKitComponent& kit,
    const Character::CreatorPick& pick);

/// The slider value at `x` pixels along a slider bar covering `bar`: the fraction of its width from its left edge,
/// clamped to [0, 1]. 0 for a bar without width or an `x` that is not a number.
[[nodiscard]] float sliderValueAt(const Junk::Ui2d::PixelRect& bar, float x) noexcept;

/// `value` moved by `steps` presses of a slider button (`SLIDER_STEP` each, negative steps lowering it), clamped to
/// [0, 1].
[[nodiscard]] float steppedValue(float value, int steps) noexcept;

/// Where the character is shown beside the creator's panel, which covers `panel` of a picture of `pictureSize`
/// pixels: the part of the picture left of the panel when the panel is taller than it is wide, otherwise the part
/// above it. The whole picture when the panel or the picture has no area.
[[nodiscard]] ViewArea viewAreaBeside(const Junk::Ui2d::PixelRect& panel, Junk::Core::Vec2 pictureSize) noexcept;

/// `name` as people read it: underscores and hyphens become spaces and the first letter is upper case, so `upper_arm`
/// reads "Upper arm".
[[nodiscard]] std::string displayName(std::string_view name);

/// A shape slider's caption: the parameter's display name and its value as a whole percentage, as in "Height 55%".
[[nodiscard]] std::string sliderCaption(std::string_view parameter, float value);

}  // namespace MakersDozen::CharacterCreator
