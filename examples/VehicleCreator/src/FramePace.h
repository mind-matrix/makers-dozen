#pragma once

#include <chrono>
#include <cstdint>
#include <limits>

namespace MakersDozen::VehicleCreator {

/// Finds the size at which pictures come in time, from nothing but when they come. The picture shrinks in steps while
/// fewer than 60 come each second. Where that does not help, because the display shows fewer or because something other
/// than the size of the picture takes the time, it gets its size back. It never grows on its own otherwise, for
/// pictures in time do not tell how much time was left.
class FramePace final {
public:
    /// Shrinks the picture to the share `least` of its width and height at most.
    explicit FramePace(float least = 0.5f) noexcept;

    /// Takes a picture that came `delta` after the one before and was drawn at the share `scale` of its width and
    /// height.
    void advance(std::chrono::nanoseconds delta, float scale) noexcept;

    /// The largest share of the picture's width and height to draw at.
    [[nodiscard]] float most() const noexcept;

private:
    /// Pictures that came one after the other.
    struct Stretch {
        std::chrono::nanoseconds m_time{};
        std::chrono::nanoseconds m_longest{};
        std::int32_t m_count = 0;
    };

    /// Answers pictures that keep coming `mean` nanoseconds after one another, which is too late.
    void shrink(double mean, float scale) noexcept;

    float m_least;
    float m_most = 1.0f;
    Stretch m_stretch{};
    /// The mean time between the pictures of the stretch before, or 0 when they came in time.
    double m_lateBefore = 0.0;
    /// The mean time between pictures above which they are late.
    double m_late;
    /// The mean time between pictures, and the largest share, before the last step that helped or is still to show
    /// whether it does.
    double m_meanBefore = std::numeric_limits<double>::max();
    float m_mostBefore = 1.0f;
    std::int32_t m_uselessSteps = 0;
};

}  // namespace MakersDozen::VehicleCreator
