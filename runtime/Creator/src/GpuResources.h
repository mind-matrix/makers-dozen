#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "StrandSheet.h"

namespace MakersDozen::Creator {

/// A texture with its view. Released with its owner.
class GpuTexture final {
public:
    /// Which mip levels a texture has.
    enum class Levels : std::uint8_t {
        ALL,
        FIRST,
    };

    /// What the texels of a texture are.
    enum class Kind : std::uint8_t {
        /// Colours encoded as sRGB, and an alpha that is not.
        COLOUR,
        VALUES,
        /// Only red and green, in half the memory.
        PAIRS,
    };

    /// Uploads `image` with its mip `levels`. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<GpuTexture> create(
        Junk::Rhi::RenderDeviceInterface& device,
        std::string_view label,
        const ColourImage& image,
        Kind kind,
        Levels levels = Levels::ALL);

    ~GpuTexture();
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;

    /// Replaces the texels of all levels by those of `images`, which have the sizes the texture was created with.
    /// Returns `false`, after logging the reason, when the device fails.
    bool write(std::span<const ColourImage> images);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;

private:
    GpuTexture(Junk::Rhi::RenderDeviceInterface& device, Kind kind);
    bool writeLevel(std::uint32_t level, const ColourImage& image);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Kind m_kind;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
};

/// A table of texels of four half floats that shaders look numbers up in. Released with its owner.
class GpuTable final {
public:
    /// Creates a table of `width` by `height` texels, all 0. Returns `nullptr`, after logging the reason, when the
    /// device fails.
    [[nodiscard]] static std::unique_ptr<GpuTable>
    create(Junk::Rhi::RenderDeviceInterface& device, std::string_view label, std::uint32_t width, std::uint32_t height);

    ~GpuTable();
    GpuTable(const GpuTable&) = delete;
    GpuTable& operator=(const GpuTable&) = delete;

    /// Replaces the first rows by `texels`, whole rows of them. Returns `false`, after logging the reason, when the
    /// device fails.
    bool write(std::span<const HalfTexel> texels);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;
    [[nodiscard]] std::uint32_t width() const noexcept;
    [[nodiscard]] std::uint32_t height() const noexcept;

private:
    GpuTable(Junk::Rhi::RenderDeviceInterface& device, std::uint32_t width, std::uint32_t height);

    Junk::Rhi::RenderDeviceInterface& m_device;
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
};

/// A mesh with its own vertex and index buffer, drawn once per part at one of its levels of detail.
class GpuMesh final {
public:
    /// One way of drawing the mesh: the first `m_share` of its triangles, or of its repeats when it has some, with a
    /// material.
    struct Part {
        Junk::Render::MaterialHandle m_material{};
        float m_share = 1.0f;
        /// Whether the part is always drawn at the coarsest level.
        bool m_isCoarse = false;
        /// Which section of each level it draws.
        std::uint32_t m_section = 0;
    };

    /// Uploads a mesh that is drawn up to `repeats` times at once. `levels` are the 32 bit indices of its levels of
    /// detail, the finest first, all of the same vertices; the finest is drawn. Each has `sections` entries, one for
    /// each section that parts can draw. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<GpuMesh> create(
        Junk::Render::ForwardRenderer& renderer,
        std::string_view label,
        const Junk::Render::MeshVertexLayout& layout,
        std::span<const std::byte> vertices,
        std::span<const std::vector<std::uint32_t>> levels,
        std::span<const Part> parts,
        std::uint32_t repeats = 1,
        std::uint32_t sections = 1);

    ~GpuMesh();
    GpuMesh(const GpuMesh&) = delete;
    GpuMesh& operator=(const GpuMesh&) = delete;

    /// Replaces the vertices by as many others. Returns `false`, after logging the reason, when the device fails.
    bool writeVertices(std::span<const std::byte> vertices);

    /// Replaces the indices of the section `section` of the level `level` by at most as many as the mesh was created
    /// with. Returns `false`, after logging the reason, when the device fails.
    bool writeIndices(std::size_t level, std::span<const std::uint32_t> indices, std::size_t section = 0);

    /// Draws the level `level` from now on, or the coarsest there is.
    void setLevel(std::size_t level);

    /// Draws the mesh `repeats` times, at most as often as it was created for.
    void setRepeats(std::uint32_t repeats);

    /// Draws only the first `share` of the triangles or repeats, from 0 to 1.
    void setShare(float share);

    /// What draws the mesh at its level of detail.
    [[nodiscard]] Junk::Render::MeshRenderer drawing() const;
    [[nodiscard]] std::size_t drawnTriangles() const noexcept;
    /// How many triangles all repeats have at the level `level`, or the coarsest there is.
    [[nodiscard]] std::size_t trianglesAt(std::size_t level) const noexcept;

private:
    /// The indices of one section of a level.
    struct Range {
        std::uint64_t m_offset = 0;
        std::size_t m_count = 0;
    };

    explicit GpuMesh(Junk::Render::ForwardRenderer& renderer);
    [[nodiscard]] std::size_t levels() const noexcept;
    [[nodiscard]] std::size_t levelOf(const Part& part) const noexcept;
    [[nodiscard]] const Range& rangeOf(std::size_t level, const Part& part) const noexcept;

    Junk::Render::ForwardRenderer& m_renderer;
    Junk::Rhi::BufferHandle m_vertices{};
    Junk::Rhi::BufferHandle m_indices{};
    Junk::Render::MeshHandle m_mesh{};
    std::vector<Part> m_parts;
    /// Those of the sections of the finest level, then those of the next.
    std::vector<Range> m_ranges;
    std::size_t m_sections = 1;
    std::size_t m_level = 0;
    std::uint32_t m_repeats = 1;
    bool m_isRepeated = false;
    float m_share = 1.0f;
};

}  // namespace MakersDozen::Creator
