#include "PictureKeeper.h"

#include <algorithm>
#include <array>
#include <utility>

#include "Junk/Render/PostProcess.h"

namespace MakersDozen::VehicleCreator {

using Junk::Runtime::DynamicResolution;
using std::chrono::nanoseconds;

namespace {

constexpr float LEAST = 0.5f;
constexpr float LOW = 0.6f;
constexpr nanoseconds IN_TIME{16'666'667};
/// How much more what moves may be off by than what stands.
constexpr float MOVING = 2.0f;

}  // namespace

std::optional<QualityWish> parseQualityWish(std::string_view name) noexcept {
    constexpr std::array<std::pair<std::string_view, QualityWish>, 3> WISHES{
        {{"auto", QualityWish::AUTO}, {"high", QualityWish::HIGH}, {"low", QualityWish::LOW}}};
    const auto wish = std::ranges::find(WISHES, name, &std::pair<std::string_view, QualityWish>::first);
    return wish == WISHES.end() ? std::nullopt : std::optional(wish->second);
}

float hiddenError(float most, float density, bool isMoving) noexcept {
    return most * std::max(density, 1.0f) * (isMoving ? MOVING : 1.0f);
}

PictureKeeper::PictureKeeper(float most) : m_most(std::clamp(most, Junk::Render::MIN_RENDER_SCALE, 1.0f)) {
    restart();
}

void PictureKeeper::restart() {
    const float least = std::min(LEAST, m_most);
    m_resolution = DynamicResolution::create({.m_targetFrameTime = IN_TIME, .m_minScale = least, .m_maxScale = m_most});
    m_pace = FramePace(least);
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
    m_pace.advance(delta, scale());
    if (m_resolution.has_value() && gpu.has_value() && gpu->m_deviceFrame != m_lastFrame) {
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
    return std::min(m_resolution.has_value() ? m_resolution->scale() : m_most, m_pace.most());
}

}  // namespace MakersDozen::VehicleCreator
