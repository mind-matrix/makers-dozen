#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {

/// The triangles of one surface taken out of a mesh, over vertices of their own.
struct SurfacePart {
    std::uint32_t m_surface = 0;
    /// For each vertex of the part, the index of the mesh vertex it copies, in the mesh's order.
    std::vector<std::uint32_t> m_sourceVertices;
    /// Three indices into `m_sourceVertices` per triangle, in the mesh's order.
    std::vector<std::uint32_t> m_indices;
};

/// A mesh split into the surfaces drawn with their own material and the rest.
struct SplitMesh {
    /// The mesh without the parts' triangles, the vertices they alone used dropped and the rest kept in order.
    SurfacedMesh m_rest;
    /// For each vertex of `m_rest`, the index of the mesh vertex it copies.
    std::vector<std::uint32_t> m_restSourceVertices;
    /// One part per surface of `partSurfaces` that has triangles, in the order `partSurfaces` names them.
    std::vector<SurfacePart> m_parts;
};

/// `mesh` with the triangles of `partSurfaces` taken out into parts. A triangle belongs to the surface of its first
/// corner, as every vertex of a triangle shares one surface.
[[nodiscard]] SplitMesh splitSurfaces(const SurfacedMesh& mesh, std::span<const std::uint32_t> partSurfaces);

}  // namespace MakersDozen::Tools::Surface
