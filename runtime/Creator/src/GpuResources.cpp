#include "GpuResources.h"

#include <algorithm>
#include <bit>

#include "Junk/Core/Log.h"
#include "Junk/Rhi/Buffer.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Texture.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::uint32_t TEXEL_BYTES = 4;
constexpr Junk::Core::Aabb EVERYWHERE{{-3.0f, -3.0f, -3.0f}, {3.0f, 3.0f, 3.0f}};

}  // namespace

GpuTexture::GpuTexture(Junk::Rhi::RenderDeviceInterface& device, bool encoded) : m_device(device), m_encoded(encoded) {
}

GpuTexture::~GpuTexture() {
    if (!m_view.isNull()) {
        m_device.release(m_view);
    }
    if (!m_texture.isNull()) {
        m_device.release(m_texture);
    }
}

std::unique_ptr<GpuTexture> GpuTexture::create(
    Junk::Rhi::RenderDeviceInterface& device,
    std::string_view label,
    const ColourImage& image,
    bool encoded) {
    std::unique_ptr<GpuTexture> texture(new GpuTexture(device, encoded));
    const auto created = device.createTexture(
        {.m_label = label,
         .m_size = {.m_width = image.m_width, .m_height = image.m_height},
         .m_format = encoded ? Junk::Rhi::TextureFormat::RGBA8_UNORM_SRGB : Junk::Rhi::TextureFormat::RGBA8_UNORM,
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST,
         .m_mipLevelCount = static_cast<std::uint32_t>(std::bit_width(std::max(image.m_width, image.m_height)))});
    if (!created) {
        JUNK_LOG_ERROR(TAG, "createTextureFailed: reason=device, label=", label);
        return nullptr;
    }
    texture->m_texture = created.value();
    const auto view = device.createTextureView(texture->m_texture, {.m_label = label});
    if (!view) {
        JUNK_LOG_ERROR(TAG, "createTextureFailed: reason=view, label=", label);
        return nullptr;
    }
    texture->m_view = view.value();
    return texture->write(image) ? std::move(texture) : nullptr;
}

bool GpuTexture::write(const ColourImage& image) {
    if (!writeLevel(0, image)) {
        return false;
    }
    std::uint32_t level = 1;
    for (const ColourImage& smaller : mipLevels(image, m_encoded)) {
        if (!writeLevel(level++, smaller)) {
            return false;
        }
    }
    return true;
}

bool GpuTexture::writeLevel(std::uint32_t level, const ColourImage& image) {
    const auto written = m_device.writeTexture(
        {.m_texture = m_texture, .m_mipLevel = level},
        std::as_bytes(std::span(image.m_texels)),
        {.m_bytesPerRow = image.m_width * TEXEL_BYTES, .m_rowsPerImage = image.m_height},
        {.m_width = image.m_width, .m_height = image.m_height});
    if (!written) {
        JUNK_LOG_ERROR(TAG, "writeTextureFailed: reason=device, level=", level);
        return false;
    }
    return true;
}

Junk::Rhi::TextureViewHandle GpuTexture::view() const noexcept {
    return m_view;
}

GpuMesh::GpuMesh(Junk::Render::ForwardRenderer& renderer) : m_renderer(renderer) {
}

GpuMesh::~GpuMesh() {
    if (!m_mesh.isNull()) {
        m_renderer.removeMesh(m_mesh);
    }
    for (const Junk::Rhi::BufferHandle buffer : {m_vertices, m_indices}) {
        if (!buffer.isNull()) {
            m_renderer.device().release(buffer);
        }
    }
}

std::unique_ptr<GpuMesh> GpuMesh::create(
    Junk::Render::ForwardRenderer& renderer,
    std::string_view label,
    const Junk::Render::MeshVertexLayout& layout,
    std::span<const std::byte> vertices,
    std::span<const std::uint32_t> indices,
    std::span<const Part> parts) {
    std::unique_ptr<GpuMesh> mesh(new GpuMesh(renderer));
    const auto vertexBuffer = renderer.device().createBuffer(
        {.m_label = label,
         .m_size = vertices.size(),
         .m_usage = Junk::Rhi::BufferUsage::VERTEX | Junk::Rhi::BufferUsage::COPY_DST});
    const auto indexBuffer = renderer.device().createBuffer(
        {.m_label = label,
         .m_size = indices.size_bytes(),
         .m_usage = Junk::Rhi::BufferUsage::INDEX | Junk::Rhi::BufferUsage::COPY_DST});
    if (vertexBuffer) {
        mesh->m_vertices = vertexBuffer.value();
    }
    if (indexBuffer) {
        mesh->m_indices = indexBuffer.value();
    }
    if (!vertexBuffer || !indexBuffer || !mesh->writeVertices(vertices) ||
        !renderer.device().writeBuffer(mesh->m_indices, 0, std::as_bytes(indices))) {
        JUNK_LOG_ERROR(TAG, "createMeshFailed: reason=device, label=", label);
        return nullptr;
    }
    mesh->m_count = indices.size();
    mesh->m_parts.assign(parts.begin(), parts.end());
    std::vector<Junk::Render::MeshPrimitive> primitives;
    for (const Part& part : parts) {
        primitives.push_back(
            {.m_vertexBuffer = mesh->m_vertices,
             .m_vertexCount = static_cast<std::uint32_t>(vertices.size() / layout.m_stride),
             .m_layout = layout,
             .m_indexBuffer = mesh->m_indices,
             .m_indexFormat = Junk::Rhi::IndexFormat::UINT32,
             .m_indexCount = static_cast<std::uint32_t>(indices.size()),
             .m_bounds = EVERYWHERE,
             .m_material = part.m_material});
    }
    const std::optional<Junk::Render::MeshHandle> added = renderer.addMesh(primitives);
    if (!added.has_value()) {
        JUNK_LOG_ERROR(TAG, "createMeshFailed: reason=rejected, label=", label);
        return nullptr;
    }
    mesh->m_mesh = *added;
    mesh->setShare(1.0f);
    return mesh;
}

bool GpuMesh::writeVertices(std::span<const std::byte> vertices) {
    if (!m_renderer.device().writeBuffer(m_vertices, 0, vertices)) {
        JUNK_LOG_ERROR(TAG, "writeMeshFailed: reason=vertices");
        return false;
    }
    return true;
}

bool GpuMesh::writeIndices(std::span<const std::uint32_t> indices) {
    if (!indices.empty() && !m_renderer.device().writeBuffer(m_indices, 0, std::as_bytes(indices))) {
        JUNK_LOG_ERROR(TAG, "writeMeshFailed: reason=indices");
        return false;
    }
    m_count = indices.size();
    setShare(m_share);
    return true;
}

void GpuMesh::setShare(float share) {
    m_share = share;
    for (std::uint32_t part = 0; part < m_parts.size(); ++part) {
        const auto triangles =
            static_cast<std::uint32_t>(static_cast<float>(m_count / 3) * share * m_parts[part].m_share);
        m_renderer.setPrimitiveRange(m_mesh, part, {.m_count = triangles * 3, .m_bounds = EVERYWHERE});
    }
}

Junk::Render::MeshHandle GpuMesh::handle() const noexcept {
    return m_mesh;
}

std::size_t GpuMesh::drawnTriangles() const noexcept {
    std::size_t triangles = 0;
    for (const Part& part : m_parts) {
        triangles += static_cast<std::size_t>(static_cast<float>(m_count / 3) * m_share * part.m_share);
    }
    return triangles;
}

}  // namespace MakersDozen::Creator
