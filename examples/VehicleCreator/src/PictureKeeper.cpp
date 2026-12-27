#include "PictureKeeper.h"

#include <algorithm>
#include <array>
#include <utility>

#include "Junk/Render/PostProcess.h"

namespace MakersDozen::VehicleCreator {

using Junk::Runtime::DynamicResolution;
using Junk::Runtime::DynamicResolutionSettings;
using std::chrono::nanoseconds;

namespace {

constexpr float LEAST = 0.5f;
constexpr float LOW = 0.6f;
constexpr nanoseconds IN_TIME{16'666'667};
/// The time between frames above which they are late, and the share of it that no display that shows 60 of them or more
/// each second goes under.
constexpr nanoseconds LATE{19'500'000};
constexpr float NEVER = 0.05f;
/// The longest time between frames that counts: longer ones are pauses.
constexpr nanoseconds PAUSE{250'000'000};

}  // namespace

std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, QualityWish>, 3> WISHES{
        {{"auto", QualityWish::AUTO}, {"high", QualityWish::HIGH}, {"low", QualityWish::LOW}}};
    const auto wish = std::ranges::find(WISHES, name, &std::pair<std::string_view, QualityWish>::first);
    return wish == WISHES.end() ? std::nullopt : std::optional(wish->second);
}

PictureKeeper::PictureKeeper(float most) : m_most(std::clamp(most, Junk::Render::MIN_RENDER_SCALE, 1.0f)) {
    restart();
}

void PictureKeeper::restart() {
    DynamicResolutionSettings settings{.m_minScale = std::min(LEAST, m_most), .m_maxScale = m_most};
    if (m_hasGpuTime) {
        settings.m_targetFrameTime = IN_TIME;
    } else {
        settings.m_targetFrameTime = LATE;
        settings.m_headroom = 1.0f;
        settings.m_raiseBelow = NEVER;
    }
    m_resolution = DynamicResolution::create(settings);
    setPowerLimits(m_limits);
}

void PictureKeeper::choose(QualityWish wish) {
    m_wish = wish;
    restart();
}

void PictureKeeper::setPowerLimits(const Junk::Runtime::PowerLimits& limits) {
    m_limits = limits;
    if (m_resolution.has_value()) {
        m_resolution->setPowerLimits(limits);
    }
}

void PictureKeeper::advance(nanoseconds delta, const std::optional<Junk::Runtime::GpuFrameTime>& gpu) {
    if (gpu.has_value() && !m_hasGpuTime) {
        m_hasGpuTime = true;
        restart();
    }
    if (!m_resolution.has_value()) {
        return;
    }
    if (!m_hasGpuTime) {
        if (delta > nanoseconds::zero() && delta < PAUSE) {
            m_resolution->update(delta);
        }
    } else if (gpu.has_value() && gpu->m_deviceFrame != m_lastFrame) {
        m_lastFrame = gpu->m_deviceFrame;
        m_resolution->update(gpu->m_duration);
    }
}

float PictureKeeper::scale() const noexcept {
    switch (m_wish) {
        case QualityWish::HIGH:
            return m_most;
        case QualityWish::LOW:
            return std::min(m_most, LOW);
        case QualityWish::AUTO:
            break;
    }
    return m_resolution.has_value() ? m_resolution->scale() : m_most;
}

}  // namespace MakersDozen::VehicleCreator
