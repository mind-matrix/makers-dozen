#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// A cut through a pod, across the line through the middles of its cuts.
struct PodCut {
    Junk::Core::Vec3 m_middle{};
    float m_halfWide = 0.05f;
    /// How far it reaches from its middle: to the upper side and to the lower one.
    float m_up = 0.05f;
    float m_down = 0.05f;
    /// The exponent of its outline: 2 is an ellipse and more is squarer.
    float m_squareness = 2.2f;
};

/// How many quads a pod is made of, and what it is made as.
struct PodMesh {
    std::size_t m_along = 8;
    std::size_t m_around = 12;
    Dress m_dress{};
    float m_shade = 1.0f;
    /// What the end at its first cut is made as, where that is something else.
    std::optional<Dress> m_firstEnd{};
};

/// Where a patch is on a pod: around it, in turns from its left side over its upper one, and along it, from its first
/// cut at 0 to its last at 1; then half its size, both ways.
struct PodPatch {
    float m_around = 0.0f;
    float m_along = 0.5f;
    float m_halfAround = 0.05f;
    float m_halfAlong = 0.05f;
    /// The exponent of its outline: 2 is an ellipse and more is squarer.
    float m_squareness = 2.0f;
    /// Whether the pod runs up instead of ahead.
    bool m_isUpright = false;
};

/// A smooth body along a line, such as a tank, a saddle or a silencer. The line stays in a plane across the vehicle's
/// left and right. The upper side of a body that runs ahead is above it, and that of one that runs up is behind it.
class Pod final {
public:
    /// Through `cuts`, at least 2, whose ends bulge by `rounding`, in metres.
    explicit Pod(std::span<const PodCut> cuts, float rounding = 0.0f);

    /// The point of the surface at `around` and `along`, as in `PodPatch`.
    [[nodiscard]] SheetPoint at(float around, float along) const;

    void addTo(MeshDraft& draft, const PodMesh& mesh) const;

    /// Lays a patch on the pod, `proud` above it. Its `ShapeVertex::m_place` goes from -1 to 1 as on a lamp: to the
    /// outside of the vehicle, and up.
    void addPatch(MeshDraft& draft, const PodPatch& patch, std::size_t segments, float proud, Dress dress) const;

private:
    [[nodiscard]] PodCut cutAt(float along) const;
    [[nodiscard]] Junk::Core::Vec3 wayAt(float along) const;
    [[nodiscard]] Junk::Core::Vec3 pointAt(float around, float along) const;

    std::vector<PodCut> m_cuts;
    /// How far each cut is along the line, from 0 to 1.
    std::vector<float> m_places;
    float m_rounding = 0.0f;
    float m_length = 1.0f;
};

}  // namespace MakersDozen::Vehicles
