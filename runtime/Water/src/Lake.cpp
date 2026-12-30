#include "MakersDozen/Water/Lake.h"

#include <cmath>

namespace MakersDozen::Water {

using Junk::Core::Vec3;

namespace {

/// How often gusts come, in radians a second, and how much the wind turns with them, in radians.
constexpr float GUST_RATE = 0.42f;
constexpr float FLURRY_RATE = 1.13f;
constexpr float VEERING = 0.10f;

}  // namespace

Lake::Lake(const Weather& weather) : m_weather(weather), m_waves(weather.m_waves, weather.m_wind) {
}

void Lake::setWeather(const Weather& weather) {
    m_weather = weather;
    m_waves = WaveField(weather.m_waves, weather.m_wind);
}

const Weather& Lake::weather() const noexcept {
    return m_weather;
}

void Lake::advance(float seconds) {
    m_seconds += seconds;
    if (m_wakes.advance(seconds)) {
        ++m_revision;
    }
    m_spray.advance(seconds, wind());
}

WavePoint Lake::at(float x, float z) const noexcept {
    return m_waves.at(x, z, m_seconds);
}

Vec3 Lake::wind() const noexcept {
    const float gust = 0.6f * std::sin(GUST_RATE * m_seconds) + 0.4f * std::sin(FLURRY_RATE * m_seconds + 1.0f);
    const float turn = VEERING * m_weather.m_gusts * std::sin(0.7f * GUST_RATE * m_seconds + 2.0f);
    const float strength = 1.0f + m_weather.m_gusts * gust;
    const Vec3& wind = m_weather.m_wind;
    return Vec3{
               wind.x * std::cos(turn) + wind.z * std::sin(turn),
               0.0f,
               wind.z * std::cos(turn) - wind.x * std::sin(turn)} *
           strength;
}

const WaveField& Lake::waves() const noexcept {
    return m_waves;
}

WakeMap& Lake::wakes() noexcept {
    return m_wakes;
}

const WakeMap& Lake::wakes() const noexcept {
    return m_wakes;
}

Spray& Lake::spray() noexcept {
    return m_spray;
}

const Spray& Lake::spray() const noexcept {
    return m_spray;
}

float Lake::seconds() const noexcept {
    return m_seconds;
}

unsigned Lake::revision() const noexcept {
    return m_revision;
}

}  // namespace MakersDozen::Water
