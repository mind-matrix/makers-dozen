#include "MakersDozen/Creator/GarmentWear.h"

#include <cmath>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
/// The furthest that cloth keeps from cloth or shoulders, in metres.
constexpr float FURTHEST = 0.1f;

bool isDistance(float value) {
    return std::isfinite(value) && value >= 0.0f && value <= FURTHEST;
}

}  // namespace

std::optional<GarmentWear> readWear(const ArrayFile& file) {
    if (!file.has("layer")) {
        return std::nullopt;
    }
    const auto layer = file.array<std::uint8_t>("layer");
    const auto parts = file.array<std::uint16_t>("parts");
    const auto tucksIn = file.array<std::uint8_t>("tucksIn");
    const auto clearance = file.array<float>("clearance");
    const auto onShoulders = file.array<float>("onShoulders");
    const auto openRings = file.array<std::uint8_t>("openRings");
    if (layer.size() != 1 || layer.front() == 0 || parts.size() != 1 || tucksIn.size() != 1 || clearance.size() != 1 ||
        !isDistance(clearance.front()) || onShoulders.size() != 1 || !isDistance(onShoulders.front()) ||
        openRings.size() != 1) {
        JUNK_LOG_ERROR(TAG, "readWearFailed: reason=arrays");
        return std::nullopt;
    }
    return GarmentWear{
        .m_layer = layer.front(),
        .m_parts = BodyParts(parts.front()),
        .m_tucksIn = tucksIn.front() != 0,
        .m_clearance = clearance.front(),
        .m_onShoulders = onShoulders.front(),
        .m_openRings = openRings.front()};
}

}  // namespace MakersDozen::Creator
