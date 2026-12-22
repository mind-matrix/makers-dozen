#pragma once

#include <array>
#include <cstdint>
#include <optional>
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

/// How `paintEyes` draws an eye: angles are from the eye's axis, seen from the eyeball's centre.
struct EyeLook {
    /// The iris's colour in linear light, darker toward its rim and streaked around it.
    std::array<float, 3> m_iris{0.16f, 0.09f, 0.045f};
    std::array<float, 3> m_white{0.78f, 0.76f, 0.73f};
    std::array<float, 3> m_pupil{0.01f, 0.01f, 0.012f};
    float m_irisRadians = 0.41f;
    float m_pupilRadians = 0.11f;
    /// The wet surface's roughness, over the white, the iris and the pupil.
    float m_roughness = 0.04f;
};

/// For each vertex of `atlas`, its direction from the centre of its eye, for `paintEyes`: a vertex is on an eye when it
/// belongs to `surface` and the texel of `regions` (the skin region image `SkinShader` reads) under its coordinates in
/// that surface's texture has alpha at least 127/255, as both sides of the eye do there. The eyes are told apart by the
/// sign of their vertices' X, and each eye's centre is the centre of the sphere that fits its vertices best. Directions
/// are in the mesh's own frame, which `paintEyes` takes as the eyes' (glTF's: +Z forward, +Y up); other vertices get
/// none, as do the vertices of an eye with fewer than four.
[[nodiscard]] std::vector<std::optional<std::array<float, 3>>>
eyeDirections(const AtlasedMesh& atlas, std::uint32_t surface, const RgbaImage& regions);

/// Paints the eyes of `atlas` into `maps`, over what `bakeAtlas` baked there: `eyeDirections[v]`, for a vertex on an
/// eye, is the unit direction from that eye's centre to the vertex in the eye's own frame (+Z along its axis, +Y up).
/// Every texel of a triangle whose corners all have a direction takes the pupil's colour within `look.m_pupilRadians`
/// of the axis, the iris's out to `look.m_irisRadians` and the white beyond, by the angle of the corners' directions
/// blended where the texel lies, with `look.m_roughness` and a flat normal. Texels of other triangles keep their
/// colours; nothing is painted when `eyeDirections` does not hold one entry per vertex.
void paintEyes(
    const AtlasedMesh& atlas,
    std::span<const std::optional<std::array<float, 3>>> eyeDirections,
    const EyeLook& look,
    AtlasMaps& maps);

/// How `paintScalp` tints the skin under hair.
struct ScalpLook {
    /// The colour the skin takes where hair covers it fully, in linear light.
    std::array<float, 3> m_colour{0.05f, 0.03f, 0.02f};
    /// How much of the skin's ambient occlusion is taken away where hair covers it fully, in [0, 1].
    float m_shading = 0.4f;
};

/// Tints the skin of `atlas` in `maps` toward `look.m_colour` under hair, over what `bakeAtlas` baked there, so that
/// the scalp does not show pale between strand cards and the hairline fades in: `shares[v]` is how much hair covers
/// vertex `v`, in [0, 1], as `coveredShares` gives it. Every texel of a triangle with a corner whose share is above 0
/// blends its base colour, in linear light, toward `look.m_colour` by its corners' shares blended where the texel
/// lies, and its occlusion is multiplied by 1 - `look.m_shading` times that share. Texels of other triangles keep
/// their colours; nothing is painted when `shares` does not hold one entry per vertex.
void paintScalp(const AtlasedMesh& atlas, std::span<const float> shares, const ScalpLook& look, AtlasMaps& maps);

}  // namespace MakersDozen::Tools::Surface
