#include "MakersDozen/Water/Spray.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Water {

using Junk::Core::Vec3;

namespace {

constexpr float GRAVITY = 9.81f;
/// How quickly the air stops drops, in one over seconds.
constexpr float AIR_DRAG = 1.4f;
/// How far below the still surface puffs are gone, in metres.
constexpr float SUNK = 0.6f;
/// How much the puffs differ in their ways and their sizes, against the speed and the size of them all.
constexpr float SCATTER = 0.28f;
constexpr float UNEVENNESS = 0.45f;
/// How long the shortest and the longest puffs fly, in seconds.
constexpr float SHORTEST = 0.45f;
constexpr float LONGEST = 0.95f;
/// The golden ratio, whose multiples spread most evenly between whole numbers.
constexpr float EVENLY = 0.618034f;

}  // namespace

float Spray::vary() {
    m_varied += EVENLY;
    m_varied -= std::floor(m_varied);
    return m_varied;
}

void Spray::toss(const Vec3& at, const Vec3& velocity, float size, float amount) {
    m_due += std::max(amount, 0.0f);
    const float speed = length(velocity);
    while (m_due >= 1.0f) {
        m_due -= 1.0f;
        if (m_puffs.size() == MOST) {
            m_puffs.erase(m_puffs.begin());
        }
        const Vec3 aside{vary() - 0.5f, vary() - 0.5f, vary() - 0.5f};
        m_puffs.push_back(
            {.m_at = at + aside * size,
             .m_velocity = velocity + aside * (2.0f * SCATTER * speed),
             .m_size = size * (1.0f + UNEVENNESS * (2.0f * vary() - 1.0f)),
             .m_life = std::lerp(SHORTEST, LONGEST, vary()),
             .m_variety = vary()});
    }
}

void Spray::advance(float seconds, const Vec3& wind) {
    const float slowed = std::exp(-AIR_DRAG * seconds);
    for (Puff& puff : m_puffs) {
        puff.m_velocity = wind + (puff.m_velocity - wind) * slowed - Vec3{0.0f, GRAVITY * seconds, 0.0f};
        puff.m_at += puff.m_velocity * seconds;
        puff.m_age += seconds;
    }
    std::erase_if(m_puffs, [](const Puff& puff) { return puff.m_age >= puff.m_life || puff.m_at.y < -SUNK; });
}

std::span<const Puff> Spray::puffs() const noexcept {
    return m_puffs;
}

void Spray::clear() {
    m_puffs.clear();
    m_due = 0.0f;
}

}  // namespace MakersDozen::Water
