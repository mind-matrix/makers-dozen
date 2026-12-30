#pragma once

#include <cstddef>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// A line along the left side of a body.
struct SkinLine {
    /// As many as the other lines of the skin have, from the tail to the nose.
    std::vector<Junk::Core::Vec3> m_points{};
    /// Whether the skin has a sharp edge there.
    bool m_isCrease = false;
};

/// How finely a skin is made, and what it is made of.
struct SkinMesh {
    /// How many quads it has along each of its lines, and between two of them.
    std::size_t m_along = 16;
    std::size_t m_across = 3;
    /// How thick it is; 0 for one that is not seen from behind.
    float m_thickness = 0.0f;
    Dress m_dress{};
    Dress m_inside{Finish::TRIM};
    float m_shade = 1.0f;
};

/// A smooth surface through lines along a body, such as a tank or a tail, with sharp edges where it needs them. Its
/// lines go round the left side from the top to the foot; one that runs along the middle joins it to the right side
/// without an edge.
class Skin final {
public:
    /// Through `lines`, at least 2, of at least 2 points each.
    explicit Skin(std::vector<SkinLine> lines);

    /// The point `across` lines from the first one, and `along` points from their first ones.
    [[nodiscard]] SheetPoint at(float across, float along) const;

    /// Adds the left side to `draft`.
    void addTo(MeshDraft& draft, const SkinMesh& mesh) const;

private:
    /// The lines between two edges.
    struct Band {
        std::size_t m_first = 0;
        std::size_t m_last = 0;
    };

    [[nodiscard]] std::vector<Band> bands() const;
    [[nodiscard]] Junk::Core::Vec3 onLine(std::ptrdiff_t line, float along, const Band& band) const;
    [[nodiscard]] Junk::Core::Vec3 pointAt(float across, float along, const Band& band) const;
    [[nodiscard]] SheetPoint at(float across, float along, const Band& band) const;
    [[nodiscard]] bool isMiddle(std::size_t line) const;

    std::vector<SkinLine> m_lines;
};

}  // namespace MakersDozen::Vehicles
