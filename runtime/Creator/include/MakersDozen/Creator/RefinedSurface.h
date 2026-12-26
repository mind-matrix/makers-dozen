#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// The shape of a refined surface: one position and unit normal per surface vertex.
struct SurfaceShape {
    std::vector<Junk::Core::Vec3> m_positions{};
    std::vector<Junk::Core::Vec3> m_normals{};
    /// Texture coordinates of the render vertices, in place of the surface's own unless empty.
    std::vector<Junk::Core::Vec2> m_uvs{};
};

/// The eight joints a surface vertex follows and their weights, which sum to 255. The four strongest are at the even
/// places, as `junkSkinMatrixOfPairs` in JunkEngine's `Skinning.slang` wants.
struct JointInfluences {
    static constexpr std::size_t COUNT = 8;

    std::array<std::uint8_t, COUNT> m_joints{};
    std::array<std::uint8_t, COUNT> m_weights{};
};

/// A surface subdivided from a coarser cage. Each surface vertex is a weighted sum of cage vertices, worked out ahead
/// of time, so a new cage gives a new surface in one pass. Drawing uses render vertices: a surface vertex with one of
/// its texture coordinates. Immutable.
class RefinedSurface final {
public:
    /// Reads the arrays `stencilRows`, `stencilVertices`, `stencilWeights`, `surfaceJoints`, `surfaceWeights`,
    /// `renderSources`, `renderUvs` and `triangles` of `file`. Returns `nullptr`, after logging the reason, when one is
    /// missing or they disagree. `cageSize` is the number of cage vertices.
    [[nodiscard]] static std::unique_ptr<RefinedSurface> create(const ArrayFile& file, std::size_t cageSize);

    /// Works out the surface over `cage` into `shape`. Precondition: `cage` has the size given to `create`.
    void refine(std::span<const Junk::Core::Vec3> cage, SurfaceShape& shape) const;

    /// Works out the normals of `shape` from its positions.
    void shade(SurfaceShape& shape) const;

    /// Each render vertex's unit tangent along its first texture coordinate, and in w the bitangent's sign.
    [[nodiscard]] std::vector<Junk::Core::Vec4> tangents(const SurfaceShape& shape) const;

    [[nodiscard]] std::size_t surfaceSize() const noexcept;
    [[nodiscard]] std::span<const JointInfluences> influences() const noexcept;
    /// The surface vertex of each render vertex.
    [[nodiscard]] std::span<const std::uint32_t> sources() const noexcept;
    [[nodiscard]] std::span<const Junk::Core::Vec2> uvs() const noexcept;
    /// The texture coordinates that the surface has as `shape`.
    [[nodiscard]] std::span<const Junk::Core::Vec2> uvs(const SurfaceShape& shape) const noexcept;
    /// Three render vertices per triangle, counter-clockwise seen from outside.
    [[nodiscard]] std::span<const std::uint32_t> triangles() const noexcept;
    /// The triangles again as levels of detail: `triangles`, then those that the file brings for afar, or those of the
    /// cage's own faces when the cage was refined.
    [[nodiscard]] std::vector<std::vector<std::uint32_t>> levels() const;
    /// The points of the surface at the corners of `triangles`.
    [[nodiscard]] std::span<const std::uint32_t> corners() const noexcept;

private:
    RefinedSurface() = default;

    std::vector<std::uint32_t> m_stencilRows;
    std::vector<std::uint16_t> m_stencilVertices;
    std::vector<float> m_stencilWeights;
    std::vector<JointInfluences> m_influences;
    std::vector<std::uint32_t> m_sources;
    std::vector<Junk::Core::Vec2> m_uvs;
    std::vector<std::uint32_t> m_triangles;
    std::vector<std::uint32_t> m_corners;
    /// Its triangles from afar, when the file brings them.
    std::vector<std::uint32_t> m_coarse;
    bool m_isRefined = false;
};

}  // namespace MakersDozen::Creator
