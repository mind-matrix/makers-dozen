#include "ScrapeAtlas.h"

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Vehicles {
namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr std::string_view LABEL = "scrapes";
constexpr std::uint32_t TEXEL_BYTES = sizeof(ScrapeMap::Texel);

}  // namespace

ScrapeAtlas::ScrapeAtlas(Junk::Rhi::RenderDeviceInterface& device) : m_device(device) {
}

ScrapeAtlas::~ScrapeAtlas() {
    if (!m_sampler.isNull()) {
        m_device.release(m_sampler);
    }
    if (!m_view.isNull()) {
        m_device.release(m_view);
    }
    if (!m_texture.isNull()) {
        m_device.release(m_texture);
    }
}

std::unique_ptr<ScrapeAtlas> ScrapeAtlas::create(Junk::Rhi::RenderDeviceInterface& device, std::uint32_t tiles) {
    std::unique_ptr<ScrapeAtlas> atlas(new ScrapeAtlas(device));
    const std::uint32_t count = std::clamp(tiles, 1U, MOST_TILES);
    const auto texture = device.createTexture(
        {.m_label = LABEL,
         .m_size = {.m_width = ScrapeMap::WIDTH, .m_height = count * ScrapeMap::HEIGHT},
         .m_format = Junk::Rhi::TextureFormat::RGBA8_UNORM,
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST});
    if (!texture) {
        JUNK_LOG_ERROR(TAG, "createScrapesFailed: reason=texture, tiles=", count);
        return nullptr;
    }
    atlas->m_texture = texture.value();
    const auto view = device.createTextureView(atlas->m_texture, {.m_label = LABEL});
    if (!view) {
        JUNK_LOG_ERROR(TAG, "createScrapesFailed: reason=view");
        return nullptr;
    }
    atlas->m_view = view.value();
    const auto sampler = device.createSampler(
        {.m_label = LABEL,
         .m_addressModeU = Junk::Rhi::AddressMode::CLAMP_TO_EDGE,
         .m_addressModeV = Junk::Rhi::AddressMode::CLAMP_TO_EDGE,
         .m_magFilter = Junk::Rhi::FilterMode::LINEAR,
         .m_minFilter = Junk::Rhi::FilterMode::LINEAR});
    if (!sampler) {
        JUNK_LOG_ERROR(TAG, "createScrapesFailed: reason=sampler");
        return nullptr;
    }
    atlas->m_sampler = sampler.value();
    for (std::uint32_t tile = count; tile > 0; --tile) {
        atlas->m_free.push_back(tile - 1);
    }
    return atlas;
}

std::optional<std::uint32_t> ScrapeAtlas::takeTile() {
    if (m_free.empty()) {
        return std::nullopt;
    }
    const std::uint32_t tile = m_free.back();
    m_free.pop_back();
    return tile;
}

void ScrapeAtlas::giveBack(std::uint32_t tile) {
    m_free.push_back(tile);
}

bool ScrapeAtlas::write(std::uint32_t tile, const ScrapeMap& map, const ScrapeArea& area) {
    const std::size_t first = area.m_firstY * std::size_t{ScrapeMap::WIDTH} + area.m_firstX;
    const auto written = m_device.writeTexture(
        {.m_texture = m_texture, .m_origin = {.m_x = area.m_firstX, .m_y = tile * ScrapeMap::HEIGHT + area.m_firstY}},
        std::as_bytes(map.texels().subspan(first)),
        {.m_bytesPerRow = ScrapeMap::WIDTH * TEXEL_BYTES, .m_rowsPerImage = area.m_lastY - area.m_firstY},
        {.m_width = area.m_lastX - area.m_firstX, .m_height = area.m_lastY - area.m_firstY});
    if (!written) {
        JUNK_LOG_ERROR(TAG, "writeScrapesFailed: reason=device, tile=", tile);
        return false;
    }
    return true;
}

Junk::Rhi::TextureViewHandle ScrapeAtlas::view() const noexcept {
    return m_view;
}

Junk::Rhi::SamplerHandle ScrapeAtlas::sampler() const noexcept {
    return m_sampler;
}

}  // namespace MakersDozen::Vehicles
