#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "GpuResources.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/SkinPaint.h"

namespace MakersDozen::Creator {

/// The texture of a character's skin, which the device paints itself: one draw blends the skins and one per mip level
/// follows, so it costs about as much to paint as a picture of its size costs to show. Released with its owner.
class SkinCanvas final {
public:
    /// The images a skin is painted from, by the names of their files in `skins/`.
    enum class Source : std::uint8_t {
        TONES,
        DETAIL,
        MARKS,
        REGIONS,
        COUNT,
    };

    /// Creates the texture, `size` texels wide and high. Returns `nullptr`, after logging the reason, when the device
    /// fails.
    [[nodiscard]] static std::unique_ptr<SkinCanvas> create(
        Junk::Rhi::RenderDeviceInterface& device,
        std::uint32_t size);

    ~SkinCanvas();
    SkinCanvas(const SkinCanvas&) = delete;
    SkinCanvas& operator=(const SkinCanvas&) = delete;

    /// Uploads `image` as `source`. Returns `false`, after logging the reason, when the device fails.
    bool setSource(Source source, const ColourImage& image);

    [[nodiscard]] bool has(Source source) const noexcept;

    /// Paints the texture, all sources being set. Returns `false`, after logging the reason, when the device fails.
    bool paint(const SkinPaint& paint);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;

private:
    /// A pipeline that draws one triangle over a whole texture.
    struct Pass {
        Junk::Rhi::ShaderModuleHandle m_module{};
        Junk::Rhi::BindGroupLayoutHandle m_groupLayout{};
        Junk::Rhi::PipelineLayoutHandle m_layout{};
        Junk::Rhi::RenderPipelineHandle m_pipeline{};
    };

    explicit SkinCanvas(Junk::Rhi::RenderDeviceInterface& device);
    bool createPass(Pass& pass, std::string_view label, std::span<const std::byte> bytes);
    bool createTexture(std::uint32_t size);
    bool createBuffers();
    bool createHalvings();
    bool createGroup();
    void draw(
        Junk::Rhi::CommandEncoderInterface& encoder,
        const Pass& pass,
        Junk::Rhi::BindGroupHandle group,
        Junk::Rhi::TextureViewHandle target);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Pass m_blend{};
    Pass m_halve{};
    Junk::Rhi::BufferHandle m_corners{};
    Junk::Rhi::BufferHandle m_uniforms{};
    Junk::Rhi::SamplerHandle m_sampler{};
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
    std::vector<Junk::Rhi::TextureViewHandle> m_levels;
    std::vector<Junk::Rhi::BindGroupHandle> m_halveGroups;
    Junk::Rhi::BindGroupHandle m_group{};
    std::array<std::unique_ptr<GpuTexture>, static_cast<std::size_t>(Source::COUNT)> m_sources;
};

}  // namespace MakersDozen::Creator
