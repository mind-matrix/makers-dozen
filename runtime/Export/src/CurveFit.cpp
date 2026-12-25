#include "MakersDozen/Export/CurveFit.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace MakersDozen::Export {

namespace {

/// What the values and the slopes at both ends of a stretch of time add to a value `share` of the way through it. The
/// slopes are per stretch.
std::array<float, 4> cubicShares(float share) {
    const float squared = share * share;
    const float cubed = squared * share;
    return {
        2.0f * cubed - 3.0f * squared + 1.0f,
        cubed - 2.0f * squared + share,
        3.0f * squared - 2.0f * cubed,
        cubed - squared};
}

/// `samples` with the slope at each.
class SlopedSamples final {
public:
    explicit SlopedSamples(const Samples& samples) :
            m_samples(samples),
            m_slopes(samples.m_values.size()),
            m_count(samples.m_values.size() / samples.m_dimensions) {
        for (std::size_t at = 0; at < m_count; ++at) {
            for (std::size_t axis = 0; axis < samples.m_dimensions; ++axis) {
                m_slopes[at * samples.m_dimensions + axis] = slopeAt(at, axis);
            }
        }
    }

    [[nodiscard]] std::size_t count() const {
        return m_count;
    }
    [[nodiscard]] float value(std::size_t at, std::size_t axis) const {
        return m_samples.m_values[at * m_samples.m_dimensions + axis];
    }
    /// Per sample.
    [[nodiscard]] float slope(std::size_t at, std::size_t axis) const {
        return m_slopes[at * m_samples.m_dimensions + axis];
    }

    /// Which sample between `from` and `to` the cubic between those is furthest from, and how far.
    [[nodiscard]] std::pair<std::size_t, float> worst(std::size_t from, std::size_t to) const {
        std::pair<std::size_t, float> found{from, 0.0f};
        const auto length = static_cast<float>(to - from);
        for (std::size_t at = from + 1; at < to; ++at) {
            const std::array<float, 4> shares = cubicShares(static_cast<float>(at - from) / length);
            for (std::size_t axis = 0; axis < m_samples.m_dimensions; ++axis) {
                const float fitted = value(from, axis) * shares[0] + slope(from, axis) * length * shares[1] +
                                     value(to, axis) * shares[2] + slope(to, axis) * length * shares[3];
                const float error = std::abs(fitted - value(at, axis));
                if (error > found.second) {
                    found = {at, error};
                }
            }
        }
        return found;
    }

private:
    [[nodiscard]] float slopeAt(std::size_t at, std::size_t axis) const {
        const std::size_t last = m_count - 1;
        if (last == 0) {
            return 0.0f;
        }
        if (at > 0 && at < last) {
            return (value(at + 1, axis) - value(at - 1, axis)) * 0.5f;
        }
        if (m_samples.m_loops) {
            return (value(1, axis) - value(last - 1, axis)) * 0.5f;
        }
        return at == 0 ? value(1, axis) - value(0, axis) : value(last, axis) - value(last - 1, axis);
    }

    Samples m_samples;
    std::vector<float> m_slopes;
    std::size_t m_count;
};

bool isStill(const Samples& samples, float tolerance) {
    for (std::size_t axis = 0; axis < samples.m_dimensions; ++axis) {
        float least = samples.m_values[axis];
        float most = least;
        for (std::size_t at = axis; at < samples.m_values.size(); at += samples.m_dimensions) {
            least = std::min(least, samples.m_values[at]);
            most = std::max(most, samples.m_values[at]);
        }
        if (most - least > tolerance) {
            return false;
        }
    }
    return true;
}

}  // namespace

Curve fitCurve(const Samples& samples, float tolerance) {
    Curve curve{.m_dimensions = samples.m_dimensions};
    if (samples.m_values.size() < samples.m_dimensions) {
        return curve;
    }
    if (isStill(samples, tolerance)) {
        curve.m_seconds = {0.0f};
        curve.m_values.assign(
            samples.m_values.begin(), samples.m_values.begin() + static_cast<std::ptrdiff_t>(samples.m_dimensions));
        curve.m_slopes.assign(samples.m_dimensions, 0.0f);
        return curve;
    }
    const SlopedSamples sloped(samples);
    std::vector<bool> isKey(sloped.count(), false);
    isKey.front() = true;
    isKey.back() = true;
    std::vector<std::pair<std::size_t, std::size_t>> stretches{{0, sloped.count() - 1}};
    while (!stretches.empty()) {
        const auto [from, to] = stretches.back();
        stretches.pop_back();
        const auto [furthest, error] = sloped.worst(from, to);
        if (error > tolerance) {
            isKey[furthest] = true;
            stretches.emplace_back(from, furthest);
            stretches.emplace_back(furthest, to);
        }
    }
    for (std::size_t at = 0; at < sloped.count(); ++at) {
        if (!isKey[at]) {
            continue;
        }
        curve.m_seconds.push_back(static_cast<float>(at) / samples.m_perSecond);
        for (std::size_t axis = 0; axis < samples.m_dimensions; ++axis) {
            curve.m_values.push_back(sloped.value(at, axis));
            curve.m_slopes.push_back(sloped.slope(at, axis) * samples.m_perSecond);
        }
    }
    return curve;
}

void evaluate(const Curve& curve, float seconds, std::span<float> out) {
    const auto value = [&](std::size_t key) {
        return std::span(curve.m_values).subspan(key * curve.m_dimensions, curve.m_dimensions);
    };
    const auto after = std::ranges::upper_bound(curve.m_seconds, seconds);
    const auto next = static_cast<std::size_t>(after - curve.m_seconds.begin());
    if (next == 0 || next == curve.keys()) {
        std::ranges::copy(value(next == 0 ? 0 : next - 1), out.begin());
        return;
    }
    const std::size_t before = next - 1;
    const float length = curve.m_seconds[next] - curve.m_seconds[before];
    const std::array<float, 4> shares = cubicShares((seconds - curve.m_seconds[before]) / length);
    for (std::size_t axis = 0; axis < curve.m_dimensions; ++axis) {
        out[axis] =
            value(before)[axis] * shares[0] + curve.m_slopes[before * curve.m_dimensions + axis] * length * shares[1] +
            value(next)[axis] * shares[2] + curve.m_slopes[next * curve.m_dimensions + axis] * length * shares[3];
    }
}

}  // namespace MakersDozen::Export
