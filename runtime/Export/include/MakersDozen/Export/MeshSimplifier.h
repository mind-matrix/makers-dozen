/// \file
/// Meshes of a character with fewer triangles, for when it is small on the screen.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/JointFit.h"

namespace MakersDozen::Export {

/// A part of a character that is looked at closely.
struct Focus {
    Junk::Core::Vec3 m_middle{};
    float m_radius = 0.0f;
    /// How many times larger than it is everything within `m_radius` metres of the middle counts.
    float m_growth = 1.0f;
};

/// Leaves out points of a mesh and draws larger triangles between the others. Every point that is left keeps its place,
/// its joints and its texture coordinates, so that the simpler mesh moves like the whole one. Texture seams, open
/// edges and places that bend at some of the moments stay for longest.
class MeshSimplifier final {
public:
    /// Prepares `mesh`, which must outlive the simplifier and whose joints move as `moments` tells.
    /// Of `foci`, those that lie within another come before it.
    MeshSimplifier(const Mesh& mesh, const JointMoments& moments, std::span<const Focus> foci = {});

    /// The corners that are left of the triangles when the surface may get about `stray` metres away from where it was,
    /// whether at rest or moved, and less in a focus. The fewer the greater `stray`, and none at all when the mesh is
    /// smaller than that.
    [[nodiscard]] std::vector<std::uint32_t> triangles(float stray) const;

private:
    const Mesh& m_mesh;
    /// For each vertex its place, with every focus as large as it counts, and then its normal followed by
    /// its places at the moments.
    std::vector<Junk::Core::Vec3> m_places{};
    std::vector<float> m_attributes{};
    std::size_t m_attributesEach = 0;
    /// The longest side of the box around the mesh, in metres.
    float m_extent = 0.0f;
};

/// `mesh` with `triangles` in place of its own, and only the points and vertices that these need.
[[nodiscard]] Mesh meshWith(const Mesh& mesh, std::span<const std::uint32_t> triangles);

/// Turns the normals that point far away from where the triangles around them face, as those of a small knob do once
/// large triangles end at it.
void mendNormals(Mesh& mesh);

}  // namespace MakersDozen::Export
