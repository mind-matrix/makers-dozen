#pragma once

#include <algorithm>

namespace MakersDozen::Creator {

/// 0 up to `low`, 1 from `high` on, and a smooth rise between them.
[[nodiscard]] inline float smoothstep(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace MakersDozen::Creator
