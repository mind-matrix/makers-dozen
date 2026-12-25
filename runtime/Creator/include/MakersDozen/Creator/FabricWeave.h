#pragma once

#include <vector>

#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/GarmentDesign.h"

namespace MakersDozen::Creator {

/// How a fabric looks and moves.
struct FabricLook {
    float m_roughness = 0.85f;
    /// How bright its fibres are at grazing angles.
    float m_fibres = 0.25f;
    /// Reflectance at normal incidence.
    float m_reflectance = 0.035f;
    /// How deep its weave is, from 0 to 1.
    float m_depth = 0.6f;
    /// How wide a tile of its weave is, in metres.
    float m_tileMetres = 0.016f;
    /// How pale the threads are that cross the dyed ones, and the cloth where it has worn off.
    float m_fading = 0.0f;
    ClothFeel m_feel{};
};

[[nodiscard]] const FabricLook& fabricLook(Fabric fabric) noexcept;

/// The fabric of `design`, as dull or glossy as it is made there.
[[nodiscard]] FabricLook fabricLook(const GarmentDesign& design) noexcept;

/// The weave of `fabric` as a tile that repeats without a seam. Red and green are the slope of its relief to the right
/// and up, as in a normal texture; blue is how much light reaches it; alpha is 0 where an undyed thread shows.
[[nodiscard]] ColourImage weaveTile(Fabric fabric);

/// `weaveTile` with its mip levels, which fade to the mean of the tile sooner than its threads get too small to see, so
/// that they never shimmer.
[[nodiscard]] std::vector<ColourImage> weaveLevels(Fabric fabric);

}  // namespace MakersDozen::Creator
