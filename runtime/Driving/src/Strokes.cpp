#include "Strokes.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace MakersDozen::Driving {

using Vehicles::OarPlace;
using Vehicles::StrokeKind;

namespace {

constexpr float PI = std::numbers::pi_v<float>;
/// How many radians of a stroke go by in a second.
constexpr float ROWING_RATE = 3.3f;
constexpr float PADDLING_RATE = 4.6f;
/// How soon the crew does as it is told, in one over seconds, and the effort below which it rests.
constexpr float EASING = 5.0f;
constexpr float RESTING = 0.02f;
/// How far an oar swings to the stern and to the bow, how deep it dips and how high it is lifted, in radians.
constexpr float OAR_SWEEP = 0.62f;
constexpr float OAR_DIP = 0.10f;
constexpr float OAR_LIFT = 0.13f;
/// The same of a paddle, and how high it is held above the deck, in metres.
constexpr float PADDLE_SWEEP = 0.75f;
constexpr float PADDLE_DIP = 0.62f;
constexpr float PADDLE_HELD = 0.34f;
/// How far an oar turns flat on its way back, in radians.
constexpr float FEATHERING = 1.2f;

}  // namespace

Strokes::Strokes(StrokeKind kind) noexcept : m_kind(kind) {
}

void Strokes::advance(float left, float right, float seconds) noexcept {
    const std::array wanted{std::clamp(left, -1.0f, 1.0f), std::clamp(right, -1.0f, 1.0f)};
    const float share = 1.0f - std::exp(-EASING * seconds);
    float most = 0.0f;
    for (std::size_t side = 0; side < 2; ++side) {
        m_efforts[side] += (wanted[side] - m_efforts[side]) * share;
        most = std::max(most, std::abs(m_efforts[side]));
    }
    const bool isPaddled = m_kind == StrokeKind::PADDLED;
    if (m_kind == StrokeKind::NONE || most < RESTING) {
        m_phase = 0.0f;
        m_pushes = {};
        m_oars = {};
        return;
    }
    m_phase = std::fmod(m_phase + (isPaddled ? PADDLING_RATE : ROWING_RATE) * seconds, 2.0f * PI);
    const float sine = std::sin(m_phase);
    const float cosine = std::cos(m_phase);
    if (isPaddled) {
        const float way = m_efforts[0] + m_efforts[1] < 0.0f ? -1.0f : 1.0f;
        const std::size_t side = sine >= 0.0f ? 0 : 1;
        m_pushes = {};
        m_pushes[side] = m_efforts[side] * PI * std::abs(sine);
        m_oars[0] = {
            .m_sweep = -way * PADDLE_SWEEP * cosine * most,
            .m_dip = PADDLE_DIP * sine * most,
            .m_lift = PADDLE_HELD * most};
        return;
    }
    for (std::size_t side = 0; side < 2; ++side) {
        const float effort = std::abs(m_efforts[side]);
        const float way = std::copysign(1.0f, m_efforts[side]);
        m_pushes[side] = m_efforts[side] * PI * std::max(sine, 0.0f);
        m_oars[side] = {
            .m_sweep = -way * OAR_SWEEP * cosine * effort,
            .m_dip = (sine > 0.0f ? OAR_DIP : OAR_LIFT) * sine * effort,
            .m_feather = FEATHERING * std::max(-sine, 0.0f) * effort};
    }
}

const std::array<float, 2>& Strokes::pushes() const noexcept {
    return m_pushes;
}

const std::array<OarPlace, 2>& Strokes::oars() const noexcept {
    return m_oars;
}

}  // namespace MakersDozen::Driving
