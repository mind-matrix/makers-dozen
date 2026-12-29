#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"

namespace MakersDozen::Vehicles {

/// Something sliding along a vehicle, in the space of its `VehicleFrame`.
struct Scrape {
    /// The middle of where it touches in the end.
    Junk::Core::Vec3 m_point{};
    /// How far it went along the vehicle, in metres.
    Junk::Core::Vec3 m_slide{};
    /// Which way the vehicle faces there, of length 1.
    Junk::Core::Vec3 m_normal{1.0f, 0.0f, 0.0f};
    /// How far from the middle it still touches along its way, in metres.
    float m_radius = 0.1f;
    /// How deep it cuts, from 0 for not at all to 1 for down to the metal within a metre.
    float m_force = 1.0f;
};

/// The part of a map that has changed, in texels: from the first ones up to and without the last ones.
struct ScrapeArea {
    std::uint32_t m_firstX = 0;
    std::uint32_t m_firstY = 0;
    std::uint32_t m_lastX = 0;
    std::uint32_t m_lastY = 0;
};

/// Where and which way the outside of a vehicle is scratched: a picture of its left, its right, its top, its front and
/// its rear, each seen straight on.
///
/// The left and the right take the upper row of the picture, the tail at the left of each and the ground at its upper
/// edge. The lower row has the top, its tail at the left and the right side of the vehicle at its upper edge, then the
/// front and the rear, the right side of the vehicle at the left of each and the ground at its upper edge.
class ScrapeMap final {
public:
    static constexpr std::uint32_t WIDTH = 256;
    static constexpr std::uint32_t HEIGHT = 128;
    /// How deep the dent of a scrape is where a texel is full, in metres.
    static constexpr float DEEPEST = 0.03f;

    /// The cosine and the sine of twice the angle that the scratches run at, from -1 at 0 to 1 at 255, how scratched
    /// the place is, and how dented. The angle is that from the first to the second axis of the side: along and up on
    /// the left and the right, along and across on the top, and across and up at the front and the rear.
    using Texel = std::array<std::uint8_t, 4>;

    /// Without a scratch, for a vehicle with the measures `frame`.
    explicit ScrapeMap(const VehicleFrame& frame);

    void scrape(const Scrape& scrape);

    /// Polishes everything out.
    void repair();

    /// How scratched the outside is at `point` where it faces `normal`, from 0 to 1.
    [[nodiscard]] float at(const Junk::Core::Vec3& point, const Junk::Core::Vec3& normal) const;
    [[nodiscard]] bool isScraped() const noexcept;

    /// Rows of `WIDTH` texels.
    [[nodiscard]] std::span<const Texel> texels() const noexcept;
    /// What has changed since the last call, or since the map was made; nothing when it has not.
    [[nodiscard]] std::optional<ScrapeArea> takeChanges() noexcept;

private:
    /// Scrapes the side of the vehicle at `side`, `share` as much as if it faced what scrapes.
    void scrapeSide(std::size_t side, const Scrape& scrape, float share);
    void markChanged(const ScrapeArea& area) noexcept;

    Junk::Core::Vec3 m_corner{};
    Junk::Core::Vec3 m_size{};
    std::vector<Texel> m_texels;
    std::optional<ScrapeArea> m_changes;
    bool m_isScraped = false;
};

}  // namespace MakersDozen::Vehicles
