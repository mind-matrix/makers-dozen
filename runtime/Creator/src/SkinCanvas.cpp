#include "SkinCanvas.h"

#include <bit>
#include <optional>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Rhi/BindGroup.h"
#include "Junk/Rhi/Buffer.h"
#include "Junk/Rhi/CommandEncoderInterface.h"
#include "Junk/Rhi/RenderPass.h"
#include "Junk/Rhi/RenderPipeline.h"
#include "Junk/Rhi/ShaderModule.h"
#include "Junk/Shader/ShaderLayouts.h"
#include "Junk/Shader/ShaderPackage.h"
#include "Junk/Shaders/SkinCanvas.h"
#include "Junk/Shaders/TextureHalve.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;
using Junk::Core::Vec2;

constexpr std::string_view TAG = "Creator";
constexpr std::array<Vec2, 3> WHOLE_TARGET{Vec2{-1.0f, -1.0f}, Vec2{3.0f, -1.0f}, Vec2{-1.0f, 3.0f}};
constexpr Rhi::TextureFormat FORMAT = Rhi::TextureFormat::RGBA8_UNORM_SRGB;
constexpr std::array<std::string_view, 4> SOURCE_NAMES{"skinTones", "skinDetail", "skinMarks", "skinRegions"};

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
        JUNK_LOG_ERROR(TAG, "createSkinCanvasFailed: reason=device, part=", what);
        return false;
    }
    handle = result.value();
    return true;
}

}  // namespace

SkinCanvas::SkinCanvas(Rhi::RenderDeviceInterface& device) : m_device(device) {
}

SkinCanvas::~SkinCanvas() {
    releaseIfSet(m_device, m_group);
    for (Rhi::BindGroupHandle& group : m_halveGroups) {
        releaseIfSet(m_device, group);
    }
    for (Rhi::TextureViewHandle& level : m_levels) {
        releaseIfSet(m_device, level);
    }
    releaseIfSet(m_device, m_view);
    releaseIfSet(m_device, m_texture);
    releaseIfSet(m_device, m_sampler);
    releaseIfSet(m_device, m_uniforms);
    releaseIfSet(m_device, m_corners);
    for (Pass* pass : {&m_blend, &m_halve}) {
        releaseIfSet(m_device, pass->m_pipeline);
        releaseIfSet(m_device, pass->m_layout);
        releaseIfSet(m_device, pass->m_groupLayout);
        releaseIfSet(m_device, pass->m_module);
    }
}

std::unique_ptr<SkinCanvas> SkinCanvas::create(Rhi::RenderDeviceInterface& device, std::uint32_t size) {
    std::unique_ptr<SkinCanvas> canvas(new SkinCanvas(device));
    const bool created = canvas->createPass(canvas->m_blend, "skinCanvas", Junk::Shaders::SkinCanvas::package()) &&
                         canvas->createPass(canvas->m_halve, "textureHalve", Junk::Shaders::TextureHalve::package()) &&
                         canvas->createBuffers() && canvas->createTexture(size) && canvas->createHalvings();
    return created ? std::move(canvas) : nullptr;
}

bool SkinCanvas::createPass(Pass& pass, std::string_view label, std::span<const std::byte> bytes) {
    const auto package = Junk::Shader::readShaderPackage(bytes);
    if (!package || !package.value().m_reflection.m_fragmentEntryPoint.has_value()) {
        JUNK_LOG_ERROR(TAG, "createSkinCanvasFailed: reason=package, part=", label);
        return false;
    }
    const Junk::Shader::ShaderReflection& reflection = package.value().m_reflection;
    const Rhi::ShaderCodeFormat format = m_device.info().m_shaderCodeFormat;
    const std::span<const std::byte> code = format == Rhi::ShaderCodeFormat::SPIRV
                                                ? std::span<const std::byte>(package.value().m_spirv)
                                                : std::as_bytes(std::span(package.value().m_wgsl));
    const std::vector<Rhi::BindGroupLayoutEntry> entries = Junk::Shader::bindGroupLayoutEntries(reflection, 0);
    if (!take(
            pass.m_module,
            m_device.createShaderModule({.m_label = label, .m_format = format, .m_code = code}),
            label) ||
        !take(pass.m_groupLayout, m_device.createBindGroupLayout({.m_label = label, .m_entries = entries}), label) ||
        !take(
            pass.m_layout,
            m_device.createPipelineLayout({.m_label = label, .m_bindGroupLayouts = std::span(&pass.m_groupLayout, 1)}),
            label)) {
        return false;
    }
    const std::array attributes{
        Rhi::VertexAttribute{.m_format = Rhi::VertexFormat::FLOAT32X2, .m_offset = 0, .m_shaderLocation = 0}};
    const Rhi::VertexBufferLayout corners{.m_arrayStride = sizeof(Vec2), .m_attributes = attributes};
    const Rhi::ColorTargetState target{.m_format = FORMAT};
    return take(
        pass.m_pipeline,
        m_device.createRenderPipeline(
            {.m_label = label,
             .m_layout = pass.m_layout,
             .m_vertex =
                 {.m_module = pass.m_module,
                  .m_entryPoint = reflection.m_vertexEntryPoint,
                  .m_buffers = std::span(&corners, 1)},
             .m_primitive = {.m_cullMode = Rhi::CullMode::NONE},
             .m_fragment =
                 Rhi::FragmentState{
                     .m_module = pass.m_module,
                     .m_entryPoint = *reflection.m_fragmentEntryPoint,
                     .m_targets = std::span(&target, 1)}}),
        label);
}

bool SkinCanvas::createBuffers() {
    return take(
               m_corners,
               m_device.createBuffer(
                   {.m_label = "skinCanvasCorners",
                    .m_size = sizeof(WHOLE_TARGET),
                    .m_usage = Rhi::BufferUsage::VERTEX | Rhi::BufferUsage::COPY_DST}),
               "corners") &&
           take(
               m_uniforms,
               m_device.createBuffer(
                   {.m_label = "skinPaint",
                    .m_size = sizeof(SkinPaint),
                    .m_usage = Rhi::BufferUsage::UNIFORM | Rhi::BufferUsage::COPY_DST}),
               "uniforms") &&
           take(
               m_sampler,
               m_device.createSampler(
                   {.m_label = "skinCanvas",
                    .m_magFilter = Rhi::FilterMode::LINEAR,
                    .m_minFilter = Rhi::FilterMode::LINEAR}),
               "sampler") &&
           static_cast<bool>(m_device.writeBuffer(m_corners, 0, std::as_bytes(std::span(WHOLE_TARGET))));
}

bool SkinCanvas::createTexture(std::uint32_t size) {
    m_levels.resize(static_cast<std::size_t>(std::bit_width(size)));
    if (!take(
            m_texture,
            m_device.createTexture(
                {.m_label = "skin",
                 .m_size = {.m_width = size, .m_height = size},
                 .m_format = FORMAT,
                 .m_usage = Rhi::TextureUsage::TEXTURE_BINDING | Rhi::TextureUsage::RENDER_ATTACHMENT,
                 .m_mipLevelCount = static_cast<std::uint32_t>(m_levels.size())}),
            "texture") ||
        !take(m_view, m_device.createTextureView(m_texture, {.m_label = "skin"}), "view")) {
        return false;
    }
    for (std::size_t level = 0; level < m_levels.size(); ++level) {
        const Rhi::TextureViewDescriptor descriptor{
            .m_label = "skinLevel", .m_baseMipLevel = static_cast<std::uint32_t>(level), .m_mipLevelCount = 1};
        if (!take(m_levels[level], m_device.createTextureView(m_texture, descriptor), "level")) {
            return false;
        }
    }
    return true;
}

bool SkinCanvas::createHalvings() {
    m_halveGroups.resize(m_levels.size() - 1);
    for (std::size_t level = 0; level < m_halveGroups.size(); ++level) {
        const std::array entries{
            Rhi::BindGroupEntry{.m_binding = 0, .m_resource = m_levels[level]},
            Rhi::BindGroupEntry{.m_binding = 1, .m_resource = m_sampler}};
        const Rhi::BindGroupDescriptor descriptor{
            .m_label = "textureHalve", .m_layout = m_halve.m_groupLayout, .m_entries = entries};
        if (!take(m_halveGroups[level], m_device.createBindGroup(descriptor), "halving")) {
            return false;
        }
    }
    return true;
}

bool SkinCanvas::setSource(Source source, const ColourImage& image) {
    const auto index = static_cast<std::size_t>(source);
    std::unique_ptr<GpuTexture> texture =
        GpuTexture::create(m_device, SOURCE_NAMES[index], image, source == Source::TONES, GpuTexture::Levels::FIRST);
    if (texture == nullptr) {
        return false;
    }
    releaseIfSet(m_device, m_group);
    m_sources[index] = std::move(texture);
    return true;
}

bool SkinCanvas::has(Source source) const noexcept {
    return m_sources[static_cast<std::size_t>(source)] != nullptr;
}

bool SkinCanvas::createGroup() {
    std::vector<Rhi::BindGroupEntry> entries{
        {.m_binding = 0, .m_resource = Rhi::BufferBinding{.m_buffer = m_uniforms}}};
    for (const std::unique_ptr<GpuTexture>& source : m_sources) {
        if (source == nullptr) {
            JUNK_LOG_ERROR(TAG, "paintSkinFailed: reason=missingSource");
            return false;
        }
        entries.push_back({.m_binding = static_cast<std::uint32_t>(entries.size()), .m_resource = source->view()});
    }
    entries.push_back({.m_binding = static_cast<std::uint32_t>(entries.size()), .m_resource = m_sampler});
    const Rhi::BindGroupDescriptor descriptor{
        .m_label = "skinCanvas", .m_layout = m_blend.m_groupLayout, .m_entries = entries};
    return take(m_group, m_device.createBindGroup(descriptor), "group");
}

void SkinCanvas::draw(
    Rhi::CommandEncoderInterface& encoder,
    const Pass& pass,
    Rhi::BindGroupHandle group,
    Rhi::TextureViewHandle target) {
    const std::array attachments{Rhi::RenderPassColorAttachment{
        .m_view = target, .m_loadOp = Rhi::LoadOp::CLEAR, .m_storeOp = Rhi::StoreOp::STORE}};
    Rhi::RenderPassEncoderInterface& commands =
        encoder.beginRenderPass({.m_label = "skinCanvas", .m_colorAttachments = attachments});
    commands.setPipeline(pass.m_pipeline);
    commands.setBindGroup(0, group, {});
    commands.setVertexBuffer(0, m_corners, 0, std::nullopt);
    commands.draw({.m_vertexCount = static_cast<std::uint32_t>(WHOLE_TARGET.size())});
    commands.end();
}

bool SkinCanvas::paint(const SkinPaint& paint) {
    if (m_group.isNull() && !createGroup()) {
        return false;
    }
    auto encoder = m_device.createCommandEncoder("skinCanvas");
    if (!encoder || !m_device.writeBuffer(m_uniforms, 0, std::as_bytes(std::span(&paint, 1)))) {
        JUNK_LOG_ERROR(TAG, "paintSkinFailed: reason=device");
        return false;
    }
    draw(*encoder.value(), m_blend, m_group, m_levels[0]);
    for (std::size_t level = 0; level < m_halveGroups.size(); ++level) {
        draw(*encoder.value(), m_halve, m_halveGroups[level], m_levels[level + 1]);
    }
    if (!m_device.submit(std::move(encoder).value())) {
        JUNK_LOG_ERROR(TAG, "paintSkinFailed: reason=submit");
        return false;
    }
    return true;
}

Rhi::TextureViewHandle SkinCanvas::view() const noexcept {
    return m_view;
}

}  // namespace MakersDozen::Creator
