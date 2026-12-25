#pragma once

#include <cstddef>
#include <span>

#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Export {

/// Samples taken at even times, `m_dimensions` numbers each.
struct Samples {
    std::span<const float> m_values{};
    std::size_t m_dimensions = 1;
    float m_perSecond = 30.0f;
    /// Whether the last sample is the first one again.
    bool m_loops = false;
};

/// The curve with few keys that is nowhere further than `tolerance` from any number of `samples`. Has one key when
/// they do not change more than that, and none when there are no samples.
[[nodiscard]] Curve fitCurve(const Samples& samples, float tolerance);

/// Writes the value of `curve` at `seconds` into `out`, which has as many numbers as its values. Before the first and
/// after the last key the value stays. Precondition: the curve has keys.
void evaluate(const Curve& curve, float seconds, std::span<float> out);

}  // namespace MakersDozen::Export
