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

/// The hair that a head has grown.
struct HeadHair {
    const Strands& m_strands;
    /// The middle of the head, and how large it is against the template's.
    Junk::Core::Vec3 m_middle{};
    float m_scale = 1.0f;
    /// Whether the hair turns around itself.
    bool m_coils = false;
    /// The strands that may stand for others; empty for all.
    std::span<const std::uint32_t> m_among{};
};

/// `hair` as locks: a strand here and there, evenly over the scalp, stands for those around it and is as much wider.
/// The locks face away from the middle of the head and have no more than about `most` triangles in all.
[[nodiscard]] HairMesh hairLocks(const HeadHair& hair, std::size_t most);

/// How plain single hairs are.
struct HairThinning {
    /// How many there are at most.
    std::size_t m_most = 0;
    /// How many points each is drawn through at most, and how many times wider than up close it is.
    std::size_t m_points = 4;
    float m_stout = 1.0f;
};

/// Every one of `strands`, or evenly chosen ones where `thinning` allows fewer, as a thin ribbon that lies on the skin
/// around its root and is painted with `ink`.
[[nodiscard]] HairMesh
singleHairs(const Strands& strands, std::span<const HairRoot> roots, HairInk ink, const HairThinning& thinning);

/// Hairs drawn one by one, without influences.
struct HairStrands {
    Export::Strands m_strands{};
    std::vector<StrandPlace> m_places{};
};

/// `hair` in the colours `inks` as no more than `most` strands, spread evenly.
[[nodiscard]] HairStrands headStrands(const HeadHair& hair, const HairInks& inks, std::size_t most);

/// `strands`, or evenly chosen ones when there are more than `most`, in the colour that `ink` has among `inks`.
[[nodiscard]] HairStrands shortStrands(const Strands& strands, HairInk ink, const HairInks& inks, std::size_t most);

/// The strands that `places` lie on, each once.
[[nodiscard]] std::vector<std::uint32_t> strandsOf(std::span<const StrandPlace> places);

/// How strands move that is known at some places on them.
class StrandInfluences final {
public:
    /// The point at each of `places` moves by the one of `influences` that has its place in the list.
    StrandInfluences(std::span<const StrandPlace> places, std::span<const Export::Influences> influences);

    /// How the strand moves at `place`, between the known places next to it. Precondition: some are known on it.
    [[nodiscard]] Export::Influences at(const StrandPlace& place) const;

private:
    struct Known {
        StrandPlace m_place{};
        Export::Influences m_influences{};
    };

    /// By strand, and along it.
    std::vector<Known> m_known{};
};

/// The texture of all ribbons, `side` texels wide and high, whose alpha tells where hair is. Hair starts at its top.
[[nodiscard]] ColourImage hairPicture(const HairInks& inks, std::uint32_t side);

}  // namespace MakersDozen::Creator
