#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Surface/Garment.h"

namespace MakersDozen::Tools::Surface {

/// The surface of the skin; garment `i` of the outfit is surface `i + 1`.
inline constexpr std::uint32_t SKIN_SURFACE = 0;

/// Metres per MakeHuman unit (decimetres); glTF's frame is MakeHuman's scaled by this.
inline constexpr double METRES_PER_MAKEHUMAN_UNIT = 0.1;

/// A character mesh whose vertices each belong to one surface, so that each can be shaded with its own material.
struct SurfacedMesh {
    Character::CharacterMesh m_mesh;
    /// One surface per vertex of `m_mesh`.
    std::vector<std::uint32_t> m_vertexSurfaces;
};

/// `bodyMesh` dressed in `garments`, worn in order from the skin outward. Each garment vertex is placed at its
/// binding's weighted sum of body vertices of `body` (in glTF's frame) plus its offset, scaled by the garment's scale
/// references; it takes the skin weights of its bound body vertices, mixed by the binding weights and cut to four.
/// A garment vertex that would sit less than 4 mm outside the garments worn beneath it at the same body vertices,
/// measured along the body's normal, is pushed out to that distance, so outer layers never pass through inner ones; one
/// of a garment that is not cut out is also kept at least 4 mm off the skin. Cut-out garments such as brows and lashes
/// keep their own distance from the skin. A rigid garment is neither pushed nor bent: each of its connected pieces
/// keeps the shape its `.obj` file gives it, placed by the scale, rotation and translation that carry it closest to
/// where its bindings put it, so that shoes keep their shape on any body and through the shape sliders.
/// Body triangles whose three corners some garment hides are removed, and body vertices left unused are dropped.
/// Fails with `INVALID_DATA` when a garment binds to a MakeHuman vertex that `model` lacks.
[[nodiscard]] Common::ToolResult<SurfacedMesh> dressBody(
    const Character::AnnyModel& model,
    const Character::RestBody& body,
    const Character::CharacterMesh& bodyMesh,
    std::span<const Garment* const> garments);

}  // namespace MakersDozen::Tools::Surface
