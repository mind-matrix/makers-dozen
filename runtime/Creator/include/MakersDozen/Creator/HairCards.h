#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/MovingPart.h"
#include "MakersDozen/Creator/Strands.h"
#include "MakersDozen/Creator/SurfaceLooks.h"
#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Creator {

/// What is painted on a ribbon of hair.
enum class HairInk : std::uint32_t {
    /// A lock of many hairs of the head, see-through between them.
    LOCK,
    /// A single hair.
    BROW,
    LASH,
    BEARD,
    BODY,
    COUNT,
};

/// Hair as ribbons with two points for each place on a strand, without influences.
struct HairMesh {
    Export::Mesh m_mesh{};
    std::vector<StrandPlace> m_places{};
};

/// The head's hair `strands` as locks: a strand here and there, evenly over the scalp, stands for those around it and
/// is as much wider. The locks face away from `middle`, the middle of the head, and have about `most` triangles in all.
/// `scale` is how large the head is against the template's, and `coils` says whether the hair turns around itself.
[[nodiscard]] HairMesh
hairLocks(const Strands& strands, const Junk::Core::Vec3& middle, float scale, bool coils, std::size_t most);

/// Every one of `strands`, or evenly chosen ones when there are more than `most`, as a thin ribbon that lies on the
/// skin around its root and is painted with `ink`.
[[nodiscard]] HairMesh
singleHairs(const Strands& strands, std::span<const HairRoot> roots, HairInk ink, std::size_t most);

/// The texture of all ribbons, `side` texels wide and high, whose alpha tells where hair is. Hair starts at its top.
[[nodiscard]] ColourImage hairPicture(const HairInks& inks, std::uint32_t side);

}  // namespace MakersDozen::Creator
