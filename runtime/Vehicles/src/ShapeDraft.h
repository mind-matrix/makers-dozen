#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "MakersDozen/Vehicles/VehicleRig.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {

/// What one part of a vehicle is made of: what light does not pass, and its panes.
struct PartDraft {
    MeshDraft m_solid{};
    MeshDraft m_glass{};
};

/// The parts of a vehicle while they are being built.
struct ShapeDraft {
    std::array<PartDraft, PART_COUNT> m_parts{};

    [[nodiscard]] PartDraft& operator[](Part part) noexcept {
        return m_parts[static_cast<std::size_t>(part)];
    }
};

/// How finely a level of detail is built.
struct ShapeDetail {
    /// The usual distance between two vertices of a panel, in metres.
    float m_cell = 0.055f;
    /// The longest an edge of a triangle is, so that dents show in large faces too; 0 for any length.
    float m_longest = 0.40f;
    /// Whether there are gaps between the panels, so that they can open.
    bool m_hasGaps = true;
    /// Whether there is anything behind the windows.
    bool m_hasInterior = true;
    /// Whether the small things that one looks for on a vehicle, such as plates, handles and badges, are there.
    bool m_hasMarks = true;
    /// Whether even smaller things such as wipers and the edges of panes are there.
    bool m_hasTrifles = true;
    /// Whether there are rods and tubes thinner than three centimetres.
    bool m_hasRods = true;
    /// Whether the vehicle is so far away that only its outline and its colours count.
    bool m_isFar = false;
    /// How many steps the rounded edge of the shoulder has.
    std::size_t m_edgeSteps = 4;
    /// How many segments a wheel has around it.
    std::size_t m_wheelSegments = 40;

    /// How many pieces a curve gets that has `finest` at the finest level, and at least `least`.
    [[nodiscard]] std::size_t pieces(std::size_t finest, std::size_t least = 3) const noexcept {
        constexpr std::size_t FINEST_SEGMENTS = 40;
        return std::max((finest * m_wheelSegments + FINEST_SEGMENTS / 2) / FINEST_SEGMENTS, least);
    }
};

}  // namespace MakersDozen::Vehicles
