#pragma once

#include <optional>

namespace MakersDozen::Driving {

/// Decides how fast an aircraft climbs: as its pilot asks, not faster down than it can stop above the ground, and not
/// at all to keep its height.
class HeightKeeper final {
public:
    /// How an aircraft is over the ground.
    struct Place {
        /// Its height in the world, and that above the ground or the water, in metres.
        float m_height = 0.0f;
        float m_above = 0.0f;
        /// How fast it climbs now, in metres a second.
        float m_climbs = 0.0f;
        /// Whether its undercarriage is out, so that it may touch down.
        bool m_isLanding = true;
    };

    /// How fast it is to climb at `place`, in metres a second, for `climb` from -1 for `slowest` down to 1 for
    /// `fastest` up. It keeps its height for 0.
    [[nodiscard]] float climbFor(const Place& place, float climb, float fastest, float slowest) noexcept;

    /// The fastest that it may sink there, as a negative climb.
    [[nodiscard]] static float floorAt(const Place& place) noexcept;

    /// Forgets the height that it keeps.
    void reset() noexcept;

private:
    std::optional<float> m_kept;
};

}  // namespace MakersDozen::Driving
