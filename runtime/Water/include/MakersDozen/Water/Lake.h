#pragma once

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Water/Spray.h"
#include "MakersDozen/Water/WakeMap.h"
#include "MakersDozen/Water/WaveField.h"

namespace MakersDozen::Water {

/// The weather over a lake.
struct Weather {
    /// How high the waves are from trough to crest at most, in metres.
    float m_waves = 0.12f;
    /// The way and the speed of the wind, in metres a second.
    Junk::Core::Vec3 m_wind{4.5f, 0.0f, 0.0f};
    /// How much stronger the wind gets in gusts, against its usual strength.
    float m_gusts = 0.25f;
};

/// Open water without an end, whose still surface is at the height 0: its waves, the wind over it, the wakes on it and
/// the spray above it.
class Lake final {
public:
    explicit Lake(const Weather& weather = {});

    /// Changes the weather from now on. The waves start over.
    void setWeather(const Weather& weather);
    [[nodiscard]] const Weather& weather() const noexcept;

    void advance(float seconds);

    /// The surface at `x` and `z`, without wakes.
    [[nodiscard]] WavePoint at(float x, float z) const noexcept;
    /// The wind at this moment, in metres a second.
    [[nodiscard]] Junk::Core::Vec3 wind() const noexcept;

    [[nodiscard]] const WaveField& waves() const noexcept;
    [[nodiscard]] WakeMap& wakes() noexcept;
    [[nodiscard]] const WakeMap& wakes() const noexcept;
    /// What boats throw up into the air.
    [[nodiscard]] Spray& spray() noexcept;
    [[nodiscard]] const Spray& spray() const noexcept;
    /// For how long the waves have been running, in seconds.
    [[nodiscard]] float seconds() const noexcept;
    /// How often the wakes have changed.
    [[nodiscard]] unsigned revision() const noexcept;

private:
    Weather m_weather{};
    WaveField m_waves;
    WakeMap m_wakes;
    Spray m_spray;
    float m_seconds = 0.0f;
    unsigned m_revision = 0;
};

}  // namespace MakersDozen::Water
