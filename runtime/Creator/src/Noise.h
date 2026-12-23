#pragma once

#include <cstdint>

namespace MakersDozen::Creator {

/// A number from 0 to 1 that looks random and is always the same for `index` and `stream`.
[[nodiscard]] inline float scatter(std::uint32_t index, std::uint32_t stream) noexcept {
    std::uint32_t value = index * 0x9E3779B1u ^ (stream + 1u) * 0x85EBCA77u;
    value = (value ^ (value >> 15u)) * 0x2C1B3C6Du;
    value = (value ^ (value >> 12u)) * 0x297A2D39u;
    value ^= value >> 15u;
    return static_cast<float>(value >> 8u) * (1.0f / 16777216.0f);
}

/// `scatter` from -1 to 1.
[[nodiscard]] inline float scatterAround(std::uint32_t index, std::uint32_t stream) noexcept {
    return scatter(index, stream) * 2.0f - 1.0f;
}

}  // namespace MakersDozen::Creator
