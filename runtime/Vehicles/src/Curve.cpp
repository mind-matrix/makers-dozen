#include "MakersDozen/Vehicles/Curve.h"

#include <cmath>

namespace MakersDozen::Vehicles {

namespace {

constexpr float LEAST_APART = 0.001f;
/// The greatest length of the pair of slopes at the ends of a stretch, against the stretch's own, that keeps it
/// monotone.
constexpr float MOST_SLOPE = 3.0f;
/// How many values on each side of a place are part of the mean around it.
constexpr int SOFT_STEPS = 4;

}  // namespace

Curve::Curve(std::initializer_list<Knot> knots) : Curve(std::span<const Knot>(knots.begin(), knots.size())) {
}

Curve::Curve(std::span<const Knot> knots) {
    for (const Knot& knot : knots) {
        const bool isApart = m_count == 0 || knot.m_at - m_knots[m_count - 1].m_at >= LEAST_APART;
        if (isApart && m_count < MOST_KNOTS) {
            m_knots[m_count++] = knot;
        }
    }
    chooseSlopes();
}

void Curve::chooseSlopes() noexcept {
    if (m_count < 2) {
        return;
    }
    std::array<float, MOST_KNOTS> straight{};
    for (std::size_t index = 0; index + 1 < m_count; ++index) {
        straight[index] =
            (m_knots[index + 1].m_value - m_knots[index].m_value) / (m_knots[index + 1].m_at - m_knots[index].m_at);
    }
    m_slopes[0] = straight[0];
    m_slopes[m_count - 1] = straight[m_count - 2];
    for (std::size_t index = 1; index + 1 < m_count; ++index) {
        const bool turns = straight[index - 1] * straight[index] <= 0.0f;
        m_slopes[index] = turns ? 0.0f : 0.5f * (straight[index - 1] + straight[index]);
    }
    for (std::size_t index = 0; index + 1 < m_count; ++index) {
        if (straight[index] == 0.0f) {
            m_slopes[index] = 0.0f;
            m_slopes[index + 1] = 0.0f;
            continue;
        }
        const float first = m_slopes[index] / straight[index];
        const float second = m_slopes[index + 1] / straight[index];
        const float size = std::sqrt(first * first + second * second);
        if (size > MOST_SLOPE) {
            m_slopes[index] = MOST_SLOPE / size * first * straight[index];
            m_slopes[index + 1] = MOST_SLOPE / size * second * straight[index];
        }
    }
}

float Curve::at(float where) const noexcept {
    if (m_count == 0) {
        return 0.0f;
    }
    const Knot& first = m_knots[0];
    const Knot& last = m_knots[m_count - 1];
    if (where <= first.m_at) {
        return first.m_value + m_slopes[0] * (where - first.m_at);
    }
    if (where >= last.m_at) {
        return last.m_value + m_slopes[m_count - 1] * (where - last.m_at);
    }
    std::size_t index = 0;
    while (where > m_knots[index + 1].m_at) {
        ++index;
    }
    const Knot& a = m_knots[index];
    const Knot& b = m_knots[index + 1];
    const float width = b.m_at - a.m_at;
    const float t = (where - a.m_at) / width;
    const float t2 = t * t;
    const float t3 = t2 * t;
    return a.m_value * (2.0f * t3 - 3.0f * t2 + 1.0f) + m_slopes[index] * width * (t3 - 2.0f * t2 + t) +
           b.m_value * (3.0f * t2 - 2.0f * t3) + m_slopes[index + 1] * width * (t3 - t2);
}

float Curve::softAt(float where, float reach) const noexcept {
    float sum = 0.0f;
    for (int step = -SOFT_STEPS; step <= SOFT_STEPS; ++step) {
        const float away = static_cast<float>(step) / static_cast<float>(SOFT_STEPS);
        const float weight = static_cast<float>(SOFT_STEPS + 1 - std::abs(step));
        sum += weight * at(where + away * reach);
    }
    return sum / static_cast<float>((SOFT_STEPS + 1) * (SOFT_STEPS + 1));
}

}  // namespace MakersDozen::Vehicles
