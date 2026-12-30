#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"

namespace MakersDozen::Water {

/// The surface of the water at one place.
struct WavePoint {
    /// Its height above still water, in metres.
    float m_height = 0.0f;
    /// How fast it rises there, in metres a second.
    float m_rise = 0.0f;
    Junk::Core::Vec3 m_normal{0.0f, 1.0f, 0.0f};
};

/// The waves that a wind raises on open water: a few trains of them that run about the way the wind blows, each as fast
/// as waves of its length are on deep water.
class WaveField final {
public:
    static constexpr std::size_t TRAINS = 6;

    /// Waves that are `height` metres from trough to crest at most, 0 for still water, in a wind that blows `towards`,
    /// whose length and height do not matter.
    WaveField(float height, const Junk::Core::Vec3& towards);

    /// The surface at `x` and `z` after `seconds`.
    [[nodiscard]] WavePoint at(float x, float z, float seconds) const noexcept;

    /// For each train: how much its phase grows with each metre along x and z, half the height of its waves, and its
    /// phase after `seconds`. The height at a place is the sum of the halves times the sines of the phases there.
    [[nodiscard]] std::array<Junk::Core::Vec4, TRAINS> trains(float seconds) const noexcept;

    [[nodiscard]] float height() const noexcept;

private:
    struct Train {
        /// Radians a metre along x and z, and a second.
        float m_alongX = 0.0f;
        float m_alongZ = 0.0f;
        float m_rate = 0.0f;
        float m_halfHeight = 0.0f;
        float m_start = 0.0f;
    };

    std::array<Train, TRAINS> m_trains{};
    float m_height = 0.0f;
};

}  // namespace MakersDozen::Water
