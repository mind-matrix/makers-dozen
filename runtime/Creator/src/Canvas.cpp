#include "Canvas.h"

#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <utility>
#include <variant>

#include "Junk/Core/Log.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Rhi/Buffer.h"
#include "Junk/Rhi/CommandEncoderInterface.h"
#include "Junk/Rhi/RenderPass.h"
#include "Junk/Rhi/RenderPipeline.h"
#include "Junk/Rhi/ShaderModule.h"
#include "Junk/Shader/ShaderLayouts.h"
#include "Junk/Shader/ShaderPackage.h"
#include "Junk/Shaders/TextureHalve.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;
using Junk::Core::Vec2;

constexpr std::string_view TAG = "Creator";
constexpr std::array<Vec2, 3> WHOLE_TARGET{Vec2{-1.0f, -1.0f}, Vec2{3.0f, -1.0f}, Vec2{-1.0f, 3.0f}};

template <typename Handle>
void releaseIfSet(Rhi::RenderDeviceInterface& device, Handle& handle) {
    if (!handle.isNull()) {
        device.release(handle);
        handle = {};
    }
}

/// Moves the outcome of a device's create function to `handle`. Returns whether there was one.
template <typename Handle, typename Result>
bool take(Handle& handle, const Result& result, std::string_view what) {
    if (!result) {
        JUNK_LOG_ERROR(TAG, "createCanvasFailed: reason=device, part=", what);
        return false;
    }
    handle = result.value();
    return true;
}

/// What prints are drawn from. The device keeps it until it has drawn them.
struct PrintResources {
    explicit PrintResources(Rhi::RenderDeviceInterface& device) : m_device(device) {
    }
    ~PrintResources() {
        for (Rhi::BindGroupHandle& group : m_groups) {
            releaseIfSet(m_device, group);
        }
        for (Rhi::BufferHandle& uniforms : m_uniforms) {
            releaseIfSet(m_device, uniforms);
        }
    }
    PrintResources(const PrintResources&) = delete;
    PrintResources& operator=(const PrintResources&) = delete;

    Rhi::RenderDeviceInterface& m_device;
    std::vector<Rhi::BufferHandle> m_uniforms;
    std::vector<Rhi::BindGroupHandle> m_groups;
};

}  // namespace

CanvasBrush::CanvasBrush(Rhi::RenderDeviceInterface& device, Rhi::TextureFormat format) :
        m_device(device), m_format(format) {
}

CanvasBrush::~CanvasBrush() {
    releaseIfSet(m_device, m_sampler);
    releaseIfSet(m_device, m_corners);
    for (Pass* pass : {&m_fill, &m_halve}) {
        releaseIfSet(m_device, pass->m_pipeline);
        releaseIfSet(m_device, pass->m_layout);
        releaseIfSet(m_device, pass->m_groupLayout);
        releaseIfSet(m_device, pass->m_module);
    }
}

std::unique_ptr<CanvasBrush> CanvasBrush::create(
    Rhi::RenderDeviceInterface& device,
    std::string_view label,
    std::span<const std::byte> bytes,
    Rhi::TextureFormat format,
    const BrushStroke& stroke) {
    const std::array attributes{
        Rhi::VertexAttribute{.m_format = Rhi::VertexFormat::FLOAT32X2, .m_offset = 0, .m_shaderLocation = 0}};
    const Rhi::VertexBufferLayout corners{.m_arrayStride = sizeof(Vec2), .m_attributes = attributes};
    BrushStroke painted = stroke;
    painted.m_vertices = stroke.m_vertices.value_or(corners);
    std::unique_ptr<CanvasBrush> brush(new CanvasBrush(device, format));
    const bool created =
        brush->createPass(brush->m_fill, label, bytes, painted) &&
        brush->createPass(
            brush->m_halve, "textureHalve", Junk::Shaders::TextureHalve::package(), {.m_vertices = corners}) &&
        brush->createShared(stroke.m_beyond);
    return created ? std::move(brush) : nullptr;
}

bool CanvasBrush::createPass(
    Pass& pass,
    std::string_view label,
    std::span<const std::byte> bytes,
    const BrushStroke& stroke) {
    const auto package = Junk::Shader::readShaderPackage(bytes);
    if (!package || !package.value().m_reflection.m_fragmentEntryPoint.has_value()) {
        JUNK_LOG_ERROR(TAG, "createCanvasFailed: reason=package, part=", label);
        return false;
    }
    const Junk::Shader::ShaderReflection& reflection = package.value().m_reflection;
    const Rhi::ShaderCodeFormat format = m_device.info().m_shaderCodeFormat;
    const std::span<const std::byte> code = format == Rhi::ShaderCodeFormat::SPIRV
                                                ? std::span<const std::byte>(package.value().m_spirv)
                                                : std::as_bytes(std::span(package.value().m_wgsl));
    pass.m_entries = Junk::Shader::bindGroupLayoutEntries(reflection, 0);
    if (!take(
            pass.m_module,
            m_device.createShaderModule({.m_label = label, .m_format = format, .m_code = code}),
            label) ||
        !take(
            pass.m_groupLayout,
            m_device.createBindGroupLayout({.m_label = label, .m_entries = pass.m_entries}),
            label) ||
        !take(
            pass.m_layout,
            m_device.createPipelineLayout({.m_label = label, .m_bindGroupLayouts = std::span(&pass.m_groupLayout, 1)}),
            label)) {
        return false;
    }
    Rhi::ColorTargetState target{.m_format = m_format};
    if (stroke.m_isPrint) {
        const Rhi::BlendFactor kept =
            stroke.m_keepsAlpha ? Rhi::BlendFactor::ONE : Rhi::BlendFactor::ONE_MINUS_SRC_ALPHA;
        target.m_blend = {
            .m_color = {.m_srcFactor = Rhi::BlendFactor::ONE, .m_dstFactor = Rhi::BlendFactor::ONE_MINUS_SRC_ALPHA},
            .m_alpha = {.m_srcFactor = Rhi::BlendFactor::ZERO, .m_dstFactor = kept}};
    }
    return take(
        pass.m_pipeline,
        m_device.createRenderPipeline(
            {.m_label = label,
             .m_layout = pass.m_layout,
             .m_vertex =
                 {.m_module = pass.m_module,
                  .m_entryPoint = reflection.m_vertexEntryPoint,
                  .m_buffers = std::span(&*stroke.m_vertices, 1)},
             .m_primitive = {.m_cullMode = Rhi::CullMode::NONE},
             .m_fragment =
                 Rhi::FragmentState{
                     .m_module = pass.m_module,
                     .m_entryPoint = *reflection.m_fragmentEntryPoint,
                     .m_targets = std::span(&target, 1)}}),
        label);
}

bool CanvasBrush::createShared(Rhi::AddressMode beyond) {
    return take(
               m_corners,
               m_device.createBuffer(
                   {.m_label = "canvasCorners",
                    .m_size = sizeof(WHOLE_TARGET),
                    .m_usage = Rhi::BufferUsage::VERTEX | Rhi::BufferUsage::COPY_DST}),
               "corners") &&
           take(
               m_sampler,
               m_device.createSampler(
                   {.m_label = "canvas",
                    .m_addressModeU = beyond,
                    .m_addressModeV = beyond,
                    .m_magFilter = Rhi::FilterMode::LINEAR,
                    .m_minFilter = Rhi::FilterMode::LINEAR,
                    .m_mipmapFilter = Rhi::FilterMode::LINEAR}),
               "sampler") &&
           static_cast<bool>(m_device.writeBuffer(m_corners, 0, std::as_bytes(std::span(WHOLE_TARGET))));
}

Canvas::Canvas(const CanvasBrush& brush, std::string_view label, Purpose purpose) :
        m_brush(brush), m_device(brush.m_device), m_label(label), m_purpose(purpose) {
}

Canvas::~Canvas() {
    releaseIfSet(m_device, m_group);
    for (Rhi::BindGroupHandle& group : m_halveGroups) {
        releaseIfSet(m_device, group);
    }
    for (Rhi::TextureViewHandle& level : m_levels) {
        releaseIfSet(m_device, level);
    }
    releaseIfSet(m_device, m_view);
    releaseIfSet(m_device, m_texture);
    releaseIfSet(m_device, m_uniforms);
}

std::unique_ptr<Canvas> Canvas::create(
    const CanvasBrush& brush,
    std::string_view label,
    std::uint32_t width,
    std::uint32_t height,
    std::size_t uniformSize,
    Purpose purpose) {
    std::unique_ptr<Canvas> canvas(new Canvas(brush, label, purpose));
    const Rhi::BufferDescriptor uniforms{
        .m_label = label, .m_size = uniformSize, .m_usage = Rhi::BufferUsage::UNIFORM | Rhi::BufferUsage::COPY_DST};
    const bool created = take(canvas->m_uniforms, canvas->m_device.createBuffer(uniforms), "uniforms") &&
                         canvas->createTexture(label, width, height) && canvas->createHalvings();
    return created ? std::move(canvas) : nullptr;
}

bool Canvas::createTexture(std::string_view label, std::uint32_t width, std::uint32_t height) {
    const bool isRead = m_purpose == Purpose::READING;
    m_size = {.m_width = width, .m_height = height};
    m_levels.resize(isRead ? 1 : static_cast<std::size_t>(std::bit_width(std::max(width, height))));
    if (!take(
            m_texture,
            m_device.createTexture(
                {.m_label = label,
                 .m_size = m_size,
                 .m_format = m_brush.m_format,
                 .m_usage = Rhi::TextureUsage::RENDER_ATTACHMENT |
                            (isRead ? Rhi::TextureUsage::COPY_SRC : Rhi::TextureUsage::TEXTURE_BINDING),
                 .m_mipLevelCount = static_cast<std::uint32_t>(m_levels.size())}),
            "texture") ||
        (!isRead && !take(m_view, m_device.createTextureView(m_texture, {.m_label = label}), "view"))) {
        return false;
    }
    for (std::size_t level = 0; level < m_levels.size(); ++level) {
        const Rhi::TextureViewDescriptor descriptor{
            .m_label = "canvasLevel", .m_baseMipLevel = static_cast<std::uint32_t>(level), .m_mipLevelCount = 1};
        if (!take(m_levels[level], m_device.createTextureView(m_texture, descriptor), "level")) {
            return false;
        }
    }
    return true;
}

bool Canvas::createHalvings() {
    m_halveGroups.resize(m_levels.size() - 1);
    for (std::size_t level = 0; level < m_halveGroups.size(); ++level) {
        const std::array entries{
            Rhi::BindGroupEntry{.m_binding = 0, .m_resource = m_levels[level]},
            Rhi::BindGroupEntry{.m_binding = 1, .m_resource = m_brush.m_sampler}};
        const Rhi::BindGroupDescriptor descriptor{
            .m_label = "textureHalve", .m_layout = m_brush.m_halve.m_groupLayout, .m_entries = entries};
        if (!take(m_halveGroups[level], m_device.createBindGroup(descriptor), "halving")) {
            return false;
        }
    }
    return true;
}

bool Canvas::bind(
    const CanvasBrush& brush,
    Rhi::BufferHandle uniforms,
    std::span<const Rhi::TextureViewHandle> sources,
    Rhi::BindGroupHandle& group) const {
    std::vector<Rhi::BindGroupEntry> entries;
    std::size_t source = 0;
    for (const Rhi::BindGroupLayoutEntry& entry : brush.m_fill.m_entries) {
        Rhi::BindingResource resource = brush.m_sampler;
        if (std::holds_alternative<Rhi::BufferBindingLayout>(entry.m_layout)) {
            resource = Rhi::BufferBinding{.m_buffer = uniforms};
        } else if (std::holds_alternative<Rhi::TextureBindingLayout>(entry.m_layout)) {
            if (source >= sources.size() || sources[source].isNull()) {
                JUNK_LOG_ERROR(TAG, "paintCanvasFailed: reason=missingSource, index=", source);
                return false;
            }
            resource = sources[source++];
        }
        entries.push_back({.m_binding = entry.m_binding, .m_resource = resource});
    }
    const Rhi::BindGroupDescriptor descriptor{
        .m_label = "canvas", .m_layout = brush.m_fill.m_groupLayout, .m_entries = entries};
    return take(group, m_device.createBindGroup(descriptor), "group");
}

void Canvas::draw(
    Rhi::CommandEncoderInterface& encoder,
    const CanvasBrush::Pass& pass,
    Rhi::BindGroupHandle group,
    Rhi::TextureViewHandle target,
    const std::optional<CanvasPrint::Mesh>& mesh,
    Rhi::LoadOp before) const {
    const std::array attachments{
        Rhi::RenderPassColorAttachment{.m_view = target, .m_loadOp = before, .m_storeOp = Rhi::StoreOp::STORE}};
    Rhi::RenderPassEncoderInterface& commands =
        encoder.beginRenderPass({.m_label = m_label, .m_colorAttachments = attachments});
    commands.setPipeline(pass.m_pipeline);
    commands.setBindGroup(0, group, {});
    if (mesh.has_value()) {
        commands.setVertexBuffer(0, mesh->m_vertices, 0, std::nullopt);
        commands.setIndexBuffer(mesh->m_indices, Rhi::IndexFormat::UINT32, 0, std::nullopt);
        commands.drawIndexed({.m_indexCount = mesh->m_indexCount, .m_firstIndex = mesh->m_firstIndex});
    } else {
        commands.setVertexBuffer(0, m_brush.m_corners, 0, std::nullopt);
        commands.draw({.m_vertexCount = static_cast<std::uint32_t>(WHOLE_TARGET.size())});
    }
    commands.end();
}

bool Canvas::paint(
    std::span<const std::byte> uniforms,
    std::span<const Rhi::TextureViewHandle> sources,
    std::span<const CanvasPrint> prints) {
    if (m_group.isNull() || !std::ranges::equal(sources, m_sources)) {
        releaseIfSet(m_device, m_group);
        if (!bind(m_brush, m_uniforms, sources, m_group)) {
            return false;
        }
        m_sources.assign(sources.begin(), sources.end());
    }
    auto encoder = m_device.createCommandEncoder(m_label);
    if (!encoder || !m_device.writeBuffer(m_uniforms, 0, uniforms)) {
        JUNK_LOG_ERROR(TAG, "paintCanvasFailed: reason=device");
        return false;
    }
    draw(*encoder.value(), m_brush.m_fill, m_group, m_levels[0]);
    PrintResources resources(m_device);
    for (const CanvasPrint& print : prints) {
        Rhi::BufferHandle& paint = resources.m_uniforms.emplace_back();
        Rhi::BindGroupHandle& group = resources.m_groups.emplace_back();
        const Rhi::BufferDescriptor described{
            .m_label = "canvasPrint",
            .m_size = print.m_uniforms.size(),
            .m_usage = Rhi::BufferUsage::UNIFORM | Rhi::BufferUsage::COPY_DST};
        if (!take(paint, m_device.createBuffer(described), "print") ||
            !m_device.writeBuffer(paint, 0, print.m_uniforms) || !bind(*print.m_brush, paint, print.m_sources, group)) {
            return false;
        }
        draw(*encoder.value(), print.m_brush->m_fill, group, m_levels[0], print.m_mesh, Rhi::LoadOp::LOAD);
    }
    for (std::size_t level = 0; level < m_halveGroups.size(); ++level) {
        draw(*encoder.value(), m_brush.m_halve, m_halveGroups[level], m_levels[level + 1]);
    }
    if (!m_device.submit(std::move(encoder).value())) {
        JUNK_LOG_ERROR(TAG, "paintCanvasFailed: reason=submit");
        return false;
    }
    return true;
}

bool Canvas::read(Rhi::TextureReadCallback onRead) const {
    if (!m_device.readTexture({.m_texture = m_texture}, m_size, std::move(onRead))) {
        JUNK_LOG_ERROR(TAG, "readCanvasFailed: reason=device");
        return false;
    }
    return true;
}

Rhi::TextureViewHandle Canvas::view() const noexcept {
    return m_view;
}

}  // namespace MakersDozen::Creator
