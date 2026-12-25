#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "Junk/Rhi/BindGroup.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "Junk/Rhi/Sampler.h"
#include "Junk/Rhi/TextureRead.h"

namespace MakersDozen::Creator {

/// A shader that fills whole textures in one draw, and the one that makes their mip levels. Outlives the canvases
/// painted with it, and is released with its owner.
class CanvasBrush final {
public:
    /// Prepares the shader package `bytes`, whose first group holds at most one uniform buffer, sampled textures and
    /// samplers, for textures of `format`. What it reads goes on past its edges as `beyond` says. Returns `nullptr`,
    /// after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<CanvasBrush> create(
        Junk::Rhi::RenderDeviceInterface& device,
        std::string_view label,
        std::span<const std::byte> bytes,
        Junk::Rhi::TextureFormat format,
        Junk::Rhi::AddressMode beyond = Junk::Rhi::AddressMode::CLAMP_TO_EDGE);

    ~CanvasBrush();
    CanvasBrush(const CanvasBrush&) = delete;
    CanvasBrush& operator=(const CanvasBrush&) = delete;

private:
    friend class Canvas;

    /// A pipeline that draws one triangle over a whole texture.
    struct Pass {
        std::vector<Junk::Rhi::BindGroupLayoutEntry> m_entries;
        Junk::Rhi::ShaderModuleHandle m_module{};
        Junk::Rhi::BindGroupLayoutHandle m_groupLayout{};
        Junk::Rhi::PipelineLayoutHandle m_layout{};
        Junk::Rhi::RenderPipelineHandle m_pipeline{};
    };

    CanvasBrush(Junk::Rhi::RenderDeviceInterface& device, Junk::Rhi::TextureFormat format);
    bool createPass(Pass& pass, std::string_view label, std::span<const std::byte> bytes);
    bool createShared(Junk::Rhi::AddressMode beyond);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureFormat m_format;
    Pass m_fill{};
    Pass m_halve{};
    Junk::Rhi::BufferHandle m_corners{};
    Junk::Rhi::SamplerHandle m_sampler{};
};

/// A texture the device paints itself: one draw fills it and one per mip level follows, so it costs about as much to
/// paint as a picture of its size costs to show. Released with its owner.
class Canvas final {
public:
    /// What a painted texture is for.
    enum class Purpose : std::uint8_t {
        DRAWING,
        /// Only for `read`: it has no mip levels.
        READING,
    };

    /// Creates a texture of `width` by `height` texels that `brush` paints from `uniformSize` bytes of uniforms.
    /// Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<Canvas> create(
        const CanvasBrush& brush,
        std::string_view label,
        std::uint32_t width,
        std::uint32_t height,
        std::size_t uniformSize,
        Purpose purpose = Purpose::DRAWING);

    ~Canvas();
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    /// Paints the texture from `uniforms` and `sources`, the textures in the order of their bindings. Returns `false`,
    /// after logging the reason, when the device fails or a source is missing.
    bool paint(std::span<const std::byte> uniforms, std::span<const Junk::Rhi::TextureViewHandle> sources);

    /// Passes the texels to `onRead` once they are on the host, during a later `processEvents` of the device. Returns
    /// `false`, after logging the reason, when the device fails; `onRead` never runs then. Precondition: the canvas is
    /// for reading.
    bool read(Junk::Rhi::TextureReadCallback onRead) const;

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;

private:
    Canvas(const CanvasBrush& brush, Purpose purpose);
    bool createTexture(std::string_view label, std::uint32_t width, std::uint32_t height);
    bool createHalvings();
    bool createGroup(std::span<const Junk::Rhi::TextureViewHandle> sources);
    void draw(
        Junk::Rhi::CommandEncoderInterface& encoder,
        const CanvasBrush::Pass& pass,
        Junk::Rhi::BindGroupHandle group,
        Junk::Rhi::TextureViewHandle target) const;

    const CanvasBrush& m_brush;
    Junk::Rhi::RenderDeviceInterface& m_device;
    Purpose m_purpose;
    Junk::Rhi::Extent3d m_size{};
    Junk::Rhi::BufferHandle m_uniforms{};
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
    std::vector<Junk::Rhi::TextureViewHandle> m_levels;
    std::vector<Junk::Rhi::BindGroupHandle> m_halveGroups;
    std::vector<Junk::Rhi::TextureViewHandle> m_sources;
    Junk::Rhi::BindGroupHandle m_group{};
};

}  // namespace MakersDozen::Creator
