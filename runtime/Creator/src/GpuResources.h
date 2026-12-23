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
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/SkinPainter.h"

namespace MakersDozen::Creator {

/// A texture with its view. Released with its owner.
class GpuTexture final {
public:
    /// Uploads `image` with all its mip levels. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<GpuTexture>
    create(Junk::Rhi::RenderDeviceInterface& device, std::string_view label, const ColourImage& image, bool encoded);

    ~GpuTexture();
    GpuTexture(const GpuTexture&) = delete;
    GpuTexture& operator=(const GpuTexture&) = delete;

    /// Replaces the texture's image by `image`, of the same size. Returns `false`, after logging the reason, when the
    /// device fails.
    bool write(const ColourImage& image);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;

private:
    GpuTexture(Junk::Rhi::RenderDeviceInterface& device, bool encoded);
    bool writeLevel(std::uint32_t level, const ColourImage& image);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
    bool m_encoded = false;
};

/// A mesh with its own vertex and index buffer, drawn once per part.
class GpuMesh final {
public:
    /// One way of drawing the mesh: the first `m_share` of its indices with a material.
    struct Part {
        Junk::Render::MaterialHandle m_material{};
        float m_share = 1.0f;
    };

    /// Uploads a mesh of 32 bit indices. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<GpuMesh> create(
        Junk::Render::ForwardRenderer& renderer,
        std::string_view label,
        const Junk::Render::MeshVertexLayout& layout,
        std::span<const std::byte> vertices,
        std::span<const std::uint32_t> indices,
        std::span<const Part> parts);

    ~GpuMesh();
    GpuMesh(const GpuMesh&) = delete;
    GpuMesh& operator=(const GpuMesh&) = delete;

    /// Replaces the vertices by as many others. Returns `false`, after logging the reason, when the device fails.
    bool writeVertices(std::span<const std::byte> vertices);

    /// Replaces the indices by at most as many as the mesh was created with. Returns `false`, after logging the
    /// reason, when the device fails.
    bool writeIndices(std::span<const std::uint32_t> indices);

    /// Draws only the first `share` of the triangles, from 0 to 1.
    void setShare(float share);

    [[nodiscard]] Junk::Render::MeshHandle handle() const noexcept;
    [[nodiscard]] std::size_t drawnTriangles() const noexcept;

private:
    explicit GpuMesh(Junk::Render::ForwardRenderer& renderer);

    Junk::Render::ForwardRenderer& m_renderer;
    Junk::Rhi::BufferHandle m_vertices{};
    Junk::Rhi::BufferHandle m_indices{};
    Junk::Render::MeshHandle m_mesh{};
    std::vector<Part> m_parts;
    std::size_t m_count = 0;
    float m_share = 1.0f;
};

}  // namespace MakersDozen::Creator
