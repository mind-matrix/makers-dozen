#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "MakersDozen/Creator/GarmentWear.h"
#include "MakersDozen/Creator/SurfaceRings.h"

namespace MakersDozen::Creator {

/// What the clothes of an outfit hide of each other and of the skin. Where they swing, what they hide could show
/// through, so it is drawn behind its place or left out. All depths are from 0 to 1, as shares of what the shaders can
/// put something behind its place.
class OutfitCover final {
public:
    /// How far behind its place skin under clothes is drawn. No more than it takes to stay under a hem, or the far
    /// side of a wide sleeve would show in front of the arm.
    static constexpr float SKIN_BEHIND = 0.25f;

    /// A garment of the outfit.
    struct Cloth {
        /// For each point of the skin, whether the garment lies over it.
        std::vector<bool> m_under{};
        GarmentWear m_wear{};
        /// Whether it keeps its place among the others by itself, as shoes do.
        bool m_isStiff = false;
    };

    /// For `outfit`, from the skin outwards, over the skin of `rings`, which must outlive this.
    OutfitCover(const SurfaceRings& rings, std::vector<Cloth> outfit);

    /// How far behind its place cloth of the layer `layer` that lies under the garments from number `first` on is
    /// drawn, for each point of the skin under it.
    [[nodiscard]] std::vector<float> behind(std::size_t first, int layer) const;

    /// Which skin lies under the garments from number `first` on, so far inside of their edges that nothing between
    /// them can be seen.
    [[nodiscard]] std::vector<bool> hidden(std::size_t first) const;

    /// How far behind its place each point of the skin is drawn: more than 0 for all that is not bare. Skin stays
    /// behind clothes that others put further back.
    [[nodiscard]] std::vector<float> skinBehind() const;

private:
    void grow(std::vector<bool>& chosen, int rings) const;

    const SurfaceRings& m_rings;
    std::vector<Cloth> m_outfit;
    /// How deep each point of the skin lies inside of the edges of each garment.
    std::vector<std::vector<float>> m_depths;
};

}  // namespace MakersDozen::Creator
