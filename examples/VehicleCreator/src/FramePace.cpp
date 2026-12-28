#include "FramePace.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace MakersDozen::VehicleCreator {

using std::chrono::nanoseconds;

namespace {

/// The time between two pictures when 60 come each second, in nanoseconds.
constexpr double IN_TIME = 1.0e9 / 60.0;
/// The share of `IN_TIME` above which pictures are late.
constexpr double LATE = 1.03;
/// The time between two pictures above which something other than drawing held them up.
constexpr nanoseconds PAUSE{500'000'000};
/// The time over which pictures are counted. Two such stretches in a row have to be late.
constexpr nanoseconds STRETCH{1'000'000'000};
/// The share of the size that would just do to aim for, and the smallest step.
constexpr double AIM = 0.97;
constexpr double SMALLEST_STEP = 0.92;
/// The share of the mean time that a step that helps gets it under.
constexpr double HELPS = 0.97;
constexpr std::int32_t MOST_USELESS_STEPS = 2;
/// How much slower than when shrinking did not help pictures have to get for another try.
constexpr double WORSE = 1.15;

}  // namespace

FramePace::FramePace(float least) noexcept : m_least(least), m_late(LATE * IN_TIME) {
}

void FramePace::advance(nanoseconds delta, float scale) noexcept {
    if (delta <= nanoseconds::zero()) {
        return;
    }
    if (delta >= PAUSE) {
        m_stretch = {};
        m_lateBefore = 0.0;
        return;
    }
    m_stretch.m_time += delta;
    m_stretch.m_longest = std::max(m_stretch.m_longest, delta);
    ++m_stretch.m_count;
    if (m_stretch.m_time < STRETCH) {
        return;
    }
    const Stretch stretch = std::exchange(m_stretch, {});
    const double mean = static_cast<double>((stretch.m_time - stretch.m_longest).count()) / (stretch.m_count - 1);
    if (mean <= m_late) {
        m_lateBefore = 0.0;
    } else if (m_lateBefore == 0.0) {
        m_lateBefore = mean;
    } else {
        shrink(0.5 * (std::exchange(m_lateBefore, 0.0) + mean), scale);
    }
}

void FramePace::shrink(double mean, float scale) noexcept {
    if (mean < HELPS * m_meanBefore) {
        m_uselessSteps = 0;
        m_meanBefore = mean;
        m_mostBefore = m_most;
    } else if (++m_uselessSteps == MOST_USELESS_STEPS) {
        m_uselessSteps = 0;
        m_meanBefore = std::numeric_limits<double>::max();
        m_most = m_mostBefore;
        m_late = WORSE * mean;
        return;
    }
    const double step = std::min(AIM * std::sqrt(IN_TIME / mean), SMALLEST_STEP);
    m_most = std::max(m_least, static_cast<float>(step) * scale);
}

float FramePace::most() const noexcept {
    return m_most;
}

}  // namespace MakersDozen::VehicleCreator
