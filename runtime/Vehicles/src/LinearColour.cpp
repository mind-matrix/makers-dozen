#include "MakersDozen/Vehicles/LinearColour.h"

#include <cmath>

namespace MakersDozen::Vehicles {

namespace {

float linearOf(std::uint32_t value) {
    const float encoded = static_cast<float>(value & 0xFFU) / 255.0f;
    return encoded <= 0.04045f ? encoded / 12.92f : std::pow((encoded + 0.055f) / 1.055f, 2.4f);
}

}  // namespace

Junk::Core::Vec3 linearColour(std::uint32_t colour) noexcept {
    return {linearOf(colour >> 16U), linearOf(colour >> 8U), linearOf(colour)};
}

}  // namespace MakersDozen::Vehicles
