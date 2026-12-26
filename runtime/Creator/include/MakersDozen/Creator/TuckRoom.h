#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/RefinedSurface.h"
#include "MakersDozen/Creator/SurfaceRings.h"

namespace MakersDozen::Creator {

/// The room that a garment leaves between the skin and itself for the clothes tucked into it, such as trousers in high
/// boots. Beyond its edges the room widens, so that what is tucked in gathers towards them.
class TuckRoom final {
public:
    /// Stands for no point of the skin.
    static constexpr std::size_t NO_SKIN = std::numeric_limits<std::size_t>::max();

    /// For a garment whose points lie over `footings`, points of `skin`, whose edges are `rings`.
    TuckRoom(const SurfaceShape& skin, const SurfaceRings& rings, std::span<const ClothLayers::Footing> footings);

    /// How far from the skin's point `point` cloth may be, in metres; infinite far away from the garment.
    [[nodiscard]] float most(std::size_t point) const;

    /// Draws the points of `cloth`, whose triangles are `corners`, into the room; `below` has the point of the skin
    /// under each or `NO_SKIN`. The normals of `cloth` need shading afterwards.
    void tuck(SurfaceShape& cloth, std::span<const std::uint32_t> corners, std::span<const std::size_t> below) const;

private:
    std::vector<Junk::Core::Vec3> m_skin;
    std::vector<Junk::Core::Vec3> m_normals;
    std::vector<float> m_most;
};

}  // namespace MakersDozen::Creator
