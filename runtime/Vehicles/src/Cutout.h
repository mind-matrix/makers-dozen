#pragma once

#include <functional>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {

/// A corner of an outline, in metres on the flat sheet that it is cut from.
struct Corner {
    float m_along = 0.0f;
    float m_up = 0.0f;
    /// How far from it, along both of its edges, the outline starts to bend; at most to the middle of an edge.
    float m_round = 0.03f;
};

using Outline = std::vector<Corner>;

/// How finely a cut sheet is made, and what it is made of.
struct CutoutMesh {
    /// The longest an edge within its face is, in metres.
    float m_cell = 0.05f;
    /// How many radians a rounded corner turns with each of its edges; 0 leaves corners sharp.
    float m_turn = 0.3f;
    float m_thickness = 0.004f;
    /// How wide the rounded edge around its face is; 0 for a sharp one.
    float m_bevel = 0.0025f;
    Dress m_outside{};
    Dress m_inside{Finish::TRIM};
    bool m_hasBack = true;
    /// Whether `ShapeVertex::m_place` goes from -1 to 1 across the outline, as on a lamp, instead of in metres.
    bool m_isLamp = false;
    float m_shade = 1.0f;
};

/// Where a point of the flat sheet ends up. The face looks to where the cross product of the way up and the way along
/// points.
using SheetPlace = std::function<Junk::Core::Vec3(const Junk::Core::Vec2&)>;

/// The points along `outline` as `mesh` has it cut: its corners are rounded, and no two are further apart than a cell.
[[nodiscard]] std::vector<Junk::Core::Vec2> edgeOf(const Outline& outline, const CutoutMesh& mesh);

/// Adds what is within `outline` and outside of `holes` to `draft`, laid out by `place`. None of the outlines crosses
/// itself or another one.
void addCutout(
    MeshDraft& draft,
    const Outline& outline,
    std::span<const Outline> holes,
    const CutoutMesh& mesh,
    const SheetPlace& place);

}  // namespace MakersDozen::Vehicles
