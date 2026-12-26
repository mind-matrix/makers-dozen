#include "MakersDozen/Creator/PushedSleeve.h"

#include <algorithm>

#include "Easing.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How far from the middle of the forearm the widest sleeve reaches, and how far beyond the wrist the longest one or a
/// hand, in metres.
constexpr float WIDEST = 0.12f;
constexpr float BEYOND = 0.25f;
/// How many times as long as it is pushed the part of a sleeve is that gathers. Cloth folds over itself below 1.5.
constexpr float GATHERS_OVER = 2.6f;
constexpr float NOTHING = 1.0e-6f;

}  // namespace

PushedSleeve::PushedSleeve(const ClothLimb& forearm, float end) :
        m_forearm(forearm),
        m_way(normalize(forearm.m_to - forearm.m_from)),
        m_length(length(forearm.m_to - forearm.m_from)),
        m_end(end) {
}

PushedSleeve::Place PushedSleeve::placeOf(const Vec3& point) const {
    const Vec3 from = point - m_forearm.m_from;
    const float along = dot(from, m_way);
    return {.m_along = along, .m_off = from - m_way * along};
}

bool PushedSleeve::isOnArm(const Place& place) const {
    return place.m_along > 0.0f && place.m_along < m_length + BEYOND && dot(place.m_off, place.m_off) < WIDEST * WIDEST;
}

bool PushedSleeve::bares(const Vec3& point) const {
    const Place place = placeOf(point);
    return isOnArm(place) && place.m_along > m_end;
}

void PushedSleeve::push(std::span<Vec3> points, const std::vector<bool>& isSleeve) const {
    float hem = 0.0f;
    for (std::size_t at = 0; at < points.size(); ++at) {
        const Place place = placeOf(points[at]);
        hem = isSleeve[at] && isOnArm(place) ? std::max(hem, place.m_along) : hem;
    }
    const float shift = hem - m_end;
    if (shift <= 0.0f) {
        return;
    }
    const float start = std::max(hem - shift * GATHERS_OVER, 0.0f);
    const float thicker = std::max(m_forearm.m_fromRadius - m_forearm.m_toRadius, 0.0f) / std::max(m_length, NOTHING);
    for (std::size_t at = 0; at < points.size(); ++at) {
        const Place place = placeOf(points[at]);
        if (isSleeve[at] && isOnArm(place) && place.m_along > start) {
            const float back = shift * smoothstep(start, hem, place.m_along);
            const float far = std::max(length(place.m_off), NOTHING);
            points[at] += place.m_off * (back * thicker / far) - m_way * back;
        }
    }
}

}  // namespace MakersDozen::Creator
