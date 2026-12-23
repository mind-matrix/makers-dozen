#pragma once

#include <span>

#include "ArrayFileWriter.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {

/// Combs `style` over a head: grows a strand at its longest from each of the follicles `roots`, along the style's
/// direction and down under its weight and out of `skin`, then finds the lock and the guide hairs each belongs to. Adds
/// what `Hairdo` reads to `out`. `clothing` is how far clothes stand off the skin below the neck, in metres: the hair
/// lies on them there. Places are given from the middle of the eyes.
///
/// Along the edge of the hair, `hairline` metres behind which each follicle is, it also finds which way and how long
/// the fine hair there lies, unless the style is too short for any.
void combStyle(
    HairStyle style,
    std::span<const HairRoot> roots,
    std::span<const float> hairline,
    const DistanceField& skin,
    float clothing,
    ArrayFileWriter& out);

}  // namespace MakersDozen::Creator
