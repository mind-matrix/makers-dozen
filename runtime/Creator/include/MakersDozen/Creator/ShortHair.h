#pragma once

#include <span>
#include <vector>

#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// The brows, lashes, beard or body hair `recipe` asks for, out of the skin `skin` describes
/// when there is one. `scale` is how large the
/// body is against the template's. Roots for which `covered` says the skin is under clothing grow nothing.
[[nodiscard]] Strands growShortHair(
    HairGroup group,
    std::span<const HairRoot> roots,
    const SkinDistanceInterface* skin,
    const CharacterRecipe& recipe,
    float scale,
    const std::vector<bool>& covered);

/// Whether the beard `style` grows from a root with the threshold `threshold`.
[[nodiscard]] bool beardGrows(BeardStyle style, float threshold) noexcept;

}  // namespace MakersDozen::Creator
