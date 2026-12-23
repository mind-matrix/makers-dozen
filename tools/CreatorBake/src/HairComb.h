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
void combStyle(
    HairStyle style,
    std::span<const HairRoot> roots,
    const DistanceField& skin,
    float clothing,
    ArrayFileWriter& out);

}  // namespace MakersDozen::Creator
