#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

#include "FramePace.h"
#include "Junk/Runtime/DynamicResolution.h"
#include "Junk/Runtime/Frame.h"

namespace MakersDozen::VehicleCreator {

/// How sharp the picture is.
enum class QualityWish {
    /// As sharp as the device draws in time.
    AUTO,
    /// As sharp as it can be, however slow that is.
    HIGH,
    /// Coarse, to spare the battery.
    LOW,
};

/// The wish named `"auto"`, `"high"` or `"low"`, or `std::nullopt`.
[[nodiscard]] std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept;

/// How many pixels, as they are drawn, a coarser level of detail may be off by without showing. `most` is what may be
/// off where a pixel is as large as one of the page's measure, `density` how many of them are drawn for each of those.
/// What moves shows less.
[[nodiscard]] float hiddenError(float most, float density, bool isMoving) noexcept;

/// Finds the size to draw pictures at so that 60 of them come each second. The picture shrinks when frames are late. A
/// device that tells how long the GPU took is kept as sharp as that allows besides.
class PictureKeeper final {
public:
    /// Draws at most the share `most` of the picture's width and height.
    explicit PictureKeeper(float most = 1.0f);

    void choose(QualityWish wish);
    void setPowerLimits(const Junk::Runtime::PowerLimits& limits);

    /// Takes a frame that came `delta` after the one before. `gpu` is the latest time the GPU took, on devices that
    /// tell.
    void advance(std::chrono::nanoseconds delta, const std::optional<Junk::Runtime::GpuFrameTime>& gpu);

    /// The share of the picture's width and height to draw at.
    [[nodiscard]] float scale() const noexcept;

private:
    void restart();

    float m_most = 1.0f;
    QualityWish m_wish = QualityWish::AUTO;
    Junk::Runtime::PowerLimits m_limits{};
    std::uint64_t m_lastFrame = 0;
    /// The size that suits the time the GPU takes and the power that is left.
    std::optional<Junk::Runtime::DynamicResolution> m_resolution{};
    /// The size at which frames come in time.
    FramePace m_pace{};
};

}  // namespace MakersDozen::VehicleCreator
