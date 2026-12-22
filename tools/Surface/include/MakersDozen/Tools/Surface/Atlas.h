#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"
#include "MakersDozen/Tools/Surface/Image.h"
#include "MakersDozen/Tools/Surface/SurfaceShader.h"

namespace MakersDozen::Tools::Surface {

/// A mesh whose texture coordinates address one square atlas shared by all its surfaces.
struct AtlasedMesh {
    /// The mesh, with `MeshVertex::m_uv` in the atlas.
    Character::CharacterMesh m_mesh;
    /// One surface per vertex.
    std::vector<std::uint32_t> m_vertexSurfaces;
    /// For each vertex, the index of the input vertex it was copied from; packing splits vertices along chart seams.
    std::vector<std::uint32_t> m_sourceVertices;
    /// Each vertex's coordinates in its surface's own texture space.
    std::vector<std::array<float, 2>> m_sourceUvs;
    /// For each vertex, how many of its surface's own texture units one atlas texel spans in the vertex's chart.
    std::vector<float> m_texelSpans;
    /// The atlas's side in texels.
    std::uint32_t m_size = 0;
};

/// The baked atlas textures.
struct AtlasMaps {
    /// sRGB-encoded base colour, alpha 1.
    RgbaImage m_baseColour;
    /// Tangent-space normals, encoded as `0.5 * n + 0.5`, alpha 1.
    RgbaImage m_normal;
    /// Ambient occlusion in red, roughness in green and metalness 0 in blue, alpha 1: glTF's channel layout, so one
    /// image serves as both the occlusion and the metallic-roughness texture.
    RgbaImage m_occlusionRoughness;
};

/// Packs the texture charts of `mesh` into one `size` by `size` atlas with xatlas, keeping each chart's orientation
/// so tangent-space normals stay valid, and charts `padding` texels apart. A chart is a set of triangles joined by
/// shared vertices. Each chart is scaled before packing so that its atlas texels per metre of surface are
/// proportional to its density: the area-weighted mean over its triangles of their corners' `vertexDensities`. So
/// every chart gets texels for its size in the world, not for the room it takes in its own texture, and a denser
/// region gets more. Fails with `INVALID_ARGUMENT` when a vertex has no density, a density is not positive or the size
/// is zero, and `UNSUPPORTED` when the charts do not fit one atlas.
[[nodiscard]] Common::ToolResult<AtlasedMesh>
packAtlas(const SurfacedMesh& mesh, std::span<const float> vertexDensities, std::uint32_t size, std::uint32_t padding);

/// Bakes the atlas of `atlas`: every texel a triangle covers is shaded by its surface's shader in that surface's
/// texture space, then covered texels are grown `padding` texels outward so filtering never reaches empty texels.
/// Texels no chart reaches are mid grey with a flat normal, no occlusion and full roughness. `shaders[s]` shades
/// surface `s`.
[[nodiscard]] AtlasMaps
bakeAtlas(const AtlasedMesh& atlas, std::span<const SurfaceShader* const> shaders, std::uint32_t padding);

/// Bakes two values given per vertex of `atlas` (`values[v]` for vertex `v`) into a `size` by `size` image, red and
/// green, blue 0 and alpha 1: every texel a triangle covers takes its corners' values blended by where the texel lies,
/// then covered texels are grown `padding` texels outward. Texels no triangle reaches, and every texel when `values`
/// does not hold one pair per vertex, take `empty`.
[[nodiscard]] RgbaImage bakeVertexValues(
    const AtlasedMesh& atlas,
    std::span<const std::array<float, 2>> values,
    std::uint32_t size,
    const std::array<float, 2>& empty,
    std::uint32_t padding);

}  // namespace MakersDozen::Tools::Surface
