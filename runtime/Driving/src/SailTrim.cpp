#include "SailTrim.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace MakersDozen::Driving {
namespace {

/// The angle to the wind at which a sail draws best, in radians.
constexpr float BEST = 0.30f;
/// How close to straight from behind the wind may turn to the other side before the sail follows it, in radians.
constexpr float GYBES = 0.35f;
/// How fast a sail swings, in radians a second, and how fast its belly follows the wind, in one over seconds.
constexpr float SWINGING = 1.9f;
constexpr float FILLING = 7.0f;
/// The angle to the wind in radians at which a sail is full.
constexpr float FULL = 0.16f;
/// How far an empty sail flutters, and how often, in radians a second.
constexpr float FLUTTER = 0.45f;
constexpr float FLUTTER_RATE = 17.0f;
/// The wind in metres a second below which a sail hangs as it is.
constexpr float CALM = 0.3f;

}  // namespace

SailTrim::SailTrim(float closest, float widest) noexcept : m_closest(closest), m_widest(widest) {
}

void SailTrim::advance(const Junk::Core::Vec3& flow, float hauled, float seconds) noexcept {
    m_seconds = std::fmod(m_seconds + seconds, 2.0f * std::numbers::pi_v<float> / FLUTTER_RATE);
    if (std::hypot(flow.x, flow.z) < CALM) {
        return;
    }
    const float wind = std::atan2(flow.x, -flow.z);
    const float away = std::abs(wind);
    const bool isBehind = away > std::numbers::pi_v<float> - GYBES;
    if (!isBehind && wind != 0.0f) {
        m_side = std::copysign(1.0f, wind);
    }
    const bool isOver = isBehind && wind * m_side < 0.0f;
    const float loose = isOver ? m_widest : std::min(away, m_widest);
    const float drawing = std::min(loose, std::clamp(away - BEST, m_closest, m_widest));
    const float wanted = m_side * std::lerp(loose, isOver ? m_widest : drawing, std::clamp(hauled, 0.0f, 1.0f));
    m_angle += std::clamp(wanted - m_angle, -SWINGING * seconds, SWINGING * seconds);
    const float belly = std::clamp(std::sin(wind - m_angle) / FULL, -1.0f, 1.0f);
    const float flutter = (1.0f - std::abs(belly)) * FLUTTER * std::sin(FLUTTER_RATE * m_seconds);
    m_fill += (belly + flutter - m_fill) * (1.0f - std::exp(-FILLING * seconds));
}

float SailTrim::angle() const noexcept {
    return m_angle;
}

float SailTrim::fill() const noexcept {
    return m_fill;
}

}  // namespace MakersDozen::Driving
