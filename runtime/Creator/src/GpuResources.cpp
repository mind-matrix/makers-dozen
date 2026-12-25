#include "GpuResources.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "Junk/Core/Log.h"
#include "Junk/Rhi/Buffer.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Texture.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::uint32_t TEXEL_BYTES = 4;
constexpr std::uint32_t PAIR_BYTES = 2;
constexpr Junk::Core::Aabb EVERYWHERE{{-3.0f, -3.0f, -3.0f}, {3.0f, 3.0f, 3.0f}};

Junk::Rhi::TextureFormat formatOf(GpuTexture::Kind kind) {
    switch (kind) {
        case GpuTexture::Kind::COLOUR:
            return Junk::Rhi::TextureFormat::RGBA8_UNORM_SRGB;
        case GpuTexture::Kind::VALUES:
            return Junk::Rhi::TextureFormat::RGBA8_UNORM;
        case GpuTexture::Kind::PAIRS:
            return Junk::Rhi::TextureFormat::RG8_UNORM;
    }
    return Junk::Rhi::TextureFormat::RGBA8_UNORM;
}

}  // namespace

GpuTexture::GpuTexture(Junk::Rhi::RenderDeviceInterface& device, Kind kind) : m_device(device), m_kind(kind) {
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
    Kind kind,
    Levels levels) {
    std::unique_ptr<GpuTexture> texture(new GpuTexture(device, kind));
    const auto count = static_cast<std::uint32_t>(std::bit_width(std::max(image.m_width, image.m_height)));
    const auto created = device.createTexture(
        {.m_label = label,
         .m_size = {.m_width = image.m_width, .m_height = image.m_height},
         .m_format = formatOf(kind),
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST,
         .m_mipLevelCount = levels == Levels::ALL ? count : 1});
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
    if (!texture->writeLevel(0, image)) {
        return nullptr;
    }
    const std::vector<ColourImage> smaller =
        levels == Levels::ALL ? mipLevels(image, kind == Kind::COLOUR) : std::vector<ColourImage>();
    for (std::size_t level = 0; level < smaller.size(); ++level) {
        if (!texture->writeLevel(static_cast<std::uint32_t>(level + 1), smaller[level])) {
            return nullptr;
        }
    }
    return texture;
}

bool GpuTexture::write(std::span<const ColourImage> images) {
    for (std::size_t level = 0; level < images.size(); ++level) {
        if (!writeLevel(static_cast<std::uint32_t>(level), images[level])) {
            return false;
        }
    }
    return true;
}

bool GpuTexture::writeLevel(std::uint32_t level, const ColourImage& image) {
    std::vector<std::uint8_t> pairs;
    if (m_kind == Kind::PAIRS) {
        pairs.resize(image.m_texels.size() / 2);
        for (std::size_t texel = 0; texel < pairs.size() / PAIR_BYTES; ++texel) {
            pairs[texel * PAIR_BYTES] = image.m_texels[texel * TEXEL_BYTES];
            pairs[texel * PAIR_BYTES + 1] = image.m_texels[texel * TEXEL_BYTES + 1];
        }
    }
    const std::uint32_t texelBytes = m_kind == Kind::PAIRS ? PAIR_BYTES : TEXEL_BYTES;
    const auto written = m_device.writeTexture(
        {.m_texture = m_texture, .m_mipLevel = level},
        std::as_bytes(std::span(m_kind == Kind::PAIRS ? pairs : image.m_texels)),
        {.m_bytesPerRow = image.m_width * texelBytes, .m_rowsPerImage = image.m_height},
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

GpuTable::GpuTable(Junk::Rhi::RenderDeviceInterface& device, std::uint32_t width, std::uint32_t height) :
        m_device(device), m_width(width), m_height(height) {
}

GpuTable::~GpuTable() {
    if (!m_view.isNull()) {
        m_device.release(m_view);
    }
    if (!m_texture.isNull()) {
        m_device.release(m_texture);
    }
}

std::unique_ptr<GpuTable> GpuTable::create(
    Junk::Rhi::RenderDeviceInterface& device,
    std::string_view label,
    std::uint32_t width,
    std::uint32_t height) {
    std::unique_ptr<GpuTable> table(new GpuTable(device, width, height));
    const auto texture = device.createTexture(
        {.m_label = label,
         .m_size = {.m_width = width, .m_height = height},
         .m_format = Junk::Rhi::TextureFormat::RGBA16_FLOAT,
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST});
    if (texture) {
        table->m_texture = texture.value();
        const auto view = device.createTextureView(table->m_texture, {.m_label = label});
        if (view) {
            table->m_view = view.value();
        }
    }
    if (table->m_view.isNull()) {
        JUNK_LOG_ERROR(TAG, "createTableFailed: reason=device, label=", label);
        return nullptr;
    }
    return table;
}

bool GpuTable::write(std::span<const HalfTexel> texels) {
    const auto rows = static_cast<std::uint32_t>(texels.size() / m_width);
    if (rows == 0 || rows > m_height) {
        JUNK_LOG_ERROR(TAG, "writeTableFailed: reason=size, rows=", rows);
        return false;
    }
    const auto written = m_device.writeTexture(
        {.m_texture = m_texture},
        std::as_bytes(texels),
        {.m_bytesPerRow = m_width * static_cast<std::uint32_t>(sizeof(HalfTexel)), .m_rowsPerImage = rows},
        {.m_width = m_width, .m_height = rows});
    if (!written) {
        JUNK_LOG_ERROR(TAG, "writeTableFailed: reason=device");
        return false;
    }
    return true;
}

Junk::Rhi::TextureViewHandle GpuTable::view() const noexcept {
    return m_view;
}

std::uint32_t GpuTable::width() const noexcept {
    return m_width;
}

std::uint32_t GpuTable::height() const noexcept {
    return m_height;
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
    std::span<const std::vector<std::uint32_t>> levels,
    std::span<const Part> parts,
    std::uint32_t repeats) {
    std::unique_ptr<GpuMesh> mesh(new GpuMesh(renderer));
    std::uint64_t size = 0;
    for (const std::vector<std::uint32_t>& level : levels) {
        mesh->m_levels.push_back({.m_offset = size, .m_count = level.size()});
        size += std::as_bytes(std::span(level)).size();
    }
    const auto vertexBuffer = renderer.device().createBuffer(
        {.m_label = label,
         .m_size = vertices.size(),
         .m_usage = Junk::Rhi::BufferUsage::VERTEX | Junk::Rhi::BufferUsage::COPY_DST});
    const auto indexBuffer = renderer.device().createBuffer(
        {.m_label = label,
         .m_size = size,
         .m_usage = Junk::Rhi::BufferUsage::INDEX | Junk::Rhi::BufferUsage::COPY_DST});
    if (vertexBuffer) {
        mesh->m_vertices = vertexBuffer.value();
    }
    if (indexBuffer) {
        mesh->m_indices = indexBuffer.value();
    }
    bool written = vertexBuffer && indexBuffer && mesh->writeVertices(vertices);
    for (std::size_t level = 0; written && level < levels.size(); ++level) {
        written = static_cast<bool>(renderer.device().writeBuffer(
            mesh->m_indices, mesh->m_levels[level].m_offset, std::as_bytes(std::span(levels[level]))));
    }
    if (!written) {
        JUNK_LOG_ERROR(TAG, "createMeshFailed: reason=device, label=", label);
        return nullptr;
    }
    mesh->m_parts.assign(parts.begin(), parts.end());
    std::vector<Junk::Render::MeshPrimitive> primitives;
    for (const Level& level : mesh->m_levels) {
        for (const Part& part : parts) {
            primitives.push_back(
                {.m_vertexBuffer = mesh->m_vertices,
                 .m_vertexCount = static_cast<std::uint32_t>(vertices.size() / layout.m_stride),
                 .m_layout = layout,
                 .m_indexBuffer = mesh->m_indices,
                 .m_indexFormat = Junk::Rhi::IndexFormat::UINT32,
                 .m_indexOffset = level.m_offset,
                 .m_indexCount = static_cast<std::uint32_t>(level.m_count),
                 .m_bounds = EVERYWHERE,
                 .m_material = part.m_material,
                 .m_repeats = repeats});
        }
    }
    const std::optional<Junk::Render::MeshHandle> added = renderer.addMesh(primitives);
    if (!added.has_value()) {
        JUNK_LOG_ERROR(TAG, "createMeshFailed: reason=rejected, label=", label);
        return nullptr;
    }
    mesh->m_mesh = *added;
    mesh->m_repeats = repeats;
    mesh->m_isRepeated = repeats > 1;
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

bool GpuMesh::writeIndices(std::size_t level, std::span<const std::uint32_t> indices) {
    if (!indices.empty() &&
        !m_renderer.device().writeBuffer(m_indices, m_levels[level].m_offset, std::as_bytes(indices))) {
        JUNK_LOG_ERROR(TAG, "writeMeshFailed: reason=indices");
        return false;
    }
    m_levels[level].m_count = indices.size();
    setShare(m_share);
    return true;
}

void GpuMesh::setLevel(std::size_t level) {
    m_level = std::min(level, m_levels.size() - 1);
}

void GpuMesh::setRepeats(std::uint32_t repeats) {
    m_repeats = repeats;
    setShare(m_share);
}

void GpuMesh::setShare(float share) {
    m_share = share;
    for (std::size_t index = 0; index < m_levels.size() * m_parts.size(); ++index) {
        const auto count = static_cast<std::uint32_t>(m_levels[index / m_parts.size()].m_count);
        const float drawn = share * m_parts[index % m_parts.size()].m_share;
        const auto triangles = static_cast<std::uint32_t>(static_cast<float>(count / 3) * drawn);
        const auto repeats = static_cast<std::uint32_t>(std::ceil(static_cast<float>(m_repeats) * drawn));
        m_renderer.setPrimitiveRange(
            m_mesh,
            static_cast<std::uint32_t>(index),
            {.m_count = m_isRepeated ? count : triangles * 3,
             .m_bounds = EVERYWHERE,
             .m_repeats = m_isRepeated ? std::max(repeats, 1u) : 0u});
    }
}

std::size_t GpuMesh::levelOf(const Part& part) const noexcept {
    return part.m_isCoarse ? m_levels.size() - 1 : m_level;
}

Junk::Render::MeshRenderer GpuMesh::drawing() const {
    std::uint64_t hidden = (std::uint64_t{1} << (m_parts.size() * m_levels.size())) - 1;
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
        hidden &= ~(std::uint64_t{1} << (levelOf(m_parts[part]) * m_parts.size() + part));
    }
    return {.mesh = m_mesh, .material = {}, .hiddenParts = hidden};
}

std::size_t GpuMesh::drawnTriangles() const noexcept {
    std::size_t triangles = 0;
    for (const Part& part : m_parts) {
        triangles += static_cast<std::size_t>(
            static_cast<float>(trianglesAt(part.m_isCoarse ? m_levels.size() : m_level)) * m_share * part.m_share);
    }
    return triangles;
}

std::size_t GpuMesh::trianglesAt(std::size_t level) const noexcept {
    return m_levels[std::min(level, m_levels.size() - 1)].m_count / 3 * m_repeats;
}

}  // namespace MakersDozen::Creator
