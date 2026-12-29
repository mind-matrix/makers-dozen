#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Junk/Rhi/RenderDeviceInterface.h"
#include "MakersDozen/Vehicles/ScrapeMap.h"

namespace MakersDozen::Vehicles {

/// The texture in which the shaders look up how vehicles are scratched: a tile for each that is, below each other.
class ScrapeAtlas final {
public:
    /// The most vehicles that show scratches at once.
    static constexpr std::uint32_t MOST_TILES = 16;

    /// Creates an atlas of `tiles` tiles, at most `MOST_TILES`. Returns `nullptr`, after logging the reason, when the
    /// device fails. `device` must outlive the atlas.
    [[nodiscard]] static std::unique_ptr<ScrapeAtlas> create(
        Junk::Rhi::RenderDeviceInterface& device,
        std::uint32_t tiles);

    ~ScrapeAtlas();
    ScrapeAtlas(const ScrapeAtlas&) = delete;
    ScrapeAtlas& operator=(const ScrapeAtlas&) = delete;

    /// A tile that nobody has taken, or nothing when all are.
    [[nodiscard]] std::optional<std::uint32_t> takeTile();
    void giveBack(std::uint32_t tile);

    /// Writes what `area` holds of `map` to the tile `tile`. Returns `false`, after logging the reason, when the device
    /// fails.
    bool write(std::uint32_t tile, const ScrapeMap& map, const ScrapeArea& area);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;
    [[nodiscard]] Junk::Rhi::SamplerHandle sampler() const noexcept;

private:
    explicit ScrapeAtlas(Junk::Rhi::RenderDeviceInterface& device);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
    Junk::Rhi::SamplerHandle m_sampler{};
    std::vector<std::uint32_t> m_free;
};

}  // namespace MakersDozen::Vehicles
