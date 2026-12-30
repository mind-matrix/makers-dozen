#include "HeightKeeper.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Driving {
namespace {

/// How fast an aircraft sinks when it touches down, in metres a second, how fast with its undercarriage folded, and how
/// much faster for each metre of height.
constexpr float TOUCHES_DOWN = 0.7f;
constexpr float COMES_DOWN = 4.0f;
constexpr float FLARES = 0.16f;
/// How quickly it returns to the height that it keeps, in one over seconds, how fast it climbs for that at most, and
/// how fast it may still climb when it begins to keep its height, in metres a second.
constexpr float RETURNS = 0.5f;
constexpr float MOST_CORRECTION = 4.0f;
constexpr float LEVEL_ENOUGH = 1.5f;

}  // namespace

float HeightKeeper::climbFor(const Place& place, float climb, float fastest, float slowest) noexcept {
    float wanted = climb >= 0.0f ? climb * fastest : climb * slowest;
    if (climb != 0.0f) {
        m_kept.reset();
    } else if (m_kept.has_value()) {
        wanted = std::clamp(RETURNS * (*m_kept - place.m_height), -MOST_CORRECTION, MOST_CORRECTION);
    } else if (std::abs(place.m_climbs) < LEVEL_ENOUGH) {
        m_kept = place.m_height;
    }
    return std::max(wanted, floorAt(place));
}

float HeightKeeper::floorAt(const Place& place) noexcept {
    return -((place.m_isLanding ? TOUCHES_DOWN : COMES_DOWN) + FLARES * place.m_above);
}

void HeightKeeper::reset() noexcept {
    m_kept.reset();
}

}  // namespace MakersDozen::Driving
