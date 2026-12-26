#include "MakersDozen/Creator/CharacterPlace.h"

#include <cmath>
#include <numbers>

#include "Turns.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

/// How fast the speed of a character follows what is measured, as a rate, so that uneven frames do not shake its hair.
constexpr float FOLLOWS = 14.0f;
/// By how much more the speed changes from one frame to the next when a character is put somewhere else, in metres a
/// second.
constexpr float LEAP = 25.0f;
/// The strongest push of speeding up and slowing down, in metres a second squared.
constexpr float STRONGEST_PUSH = 14.0f;
/// How far a character turns itself in one frame at most, in radians.
constexpr float FURTHEST_TURN = 1.2f;

float apart(float from, float to) {
    return std::abs(std::remainder(to - from, 2.0f * std::numbers::pi_v<float>));
}

}  // namespace

Quat turnOf(const CharacterPlace& place) {
    return turnAbout({0.0f, 1.0f, 0.0f}, place.m_heading);
}

void AirFlow::advance(const CharacterPlace& place, float speed, float seconds) {
    m_isSnapped = m_isKnown && apart(m_place.m_heading, place.m_heading) > FURTHEST_TURN;
    m_air.m_push = {};
    if (place.m_onTheSpot) {
        m_velocity = rotate(turnOf(place), {0.0f, 0.0f, speed});
    } else if (m_isKnown && seconds > 0.0f) {
        const Vec3 measured = (place.m_position - m_place.m_position) * (1.0f / seconds);
        if (length(measured - m_velocity) > LEAP) {
            m_velocity = {};
        } else {
            const Vec3 change = (measured - m_velocity) * (1.0f - std::exp(-FOLLOWS * seconds));
            const Vec3 push = change * (-1.0f / seconds);
            const float strength = length(push);
            m_air.m_push = strength > STRONGEST_PUSH ? push * (STRONGEST_PUSH / strength) : push;
            m_velocity = m_velocity + change;
        }
    }
    m_air.m_wind = place.m_wind - m_velocity;
    m_place = place;
    m_isKnown = true;
}

const Air& AirFlow::air() const noexcept {
    return m_air;
}

bool AirFlow::isSnapped() const noexcept {
    return m_isSnapped;
}

}  // namespace MakersDozen::Creator
