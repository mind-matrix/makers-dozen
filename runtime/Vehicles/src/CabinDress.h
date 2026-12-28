#pragma once

#include <cstdint>

#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {

/// The patterns of `Finish::CABIN`, as the shader of vehicles draws them.
enum class CabinPattern : std::uint32_t {
    /// Dark plastic with a soft grain.
    PLASTIC,
    /// The light cloth under a roof.
    CLOTH,
    CARPET,
    PLYWOOD,
    /// The red of a button that lets a belt go.
    RED,
};

/// The patterns of `Finish::SEAT`. `ShapeVertex::m_place` is in metres on them.
enum class SeatPattern : std::uint32_t {
    PLAIN,
    /// Channels across, with a seam at both sides.
    QUILTED,
    /// A little darker and smoother.
    LEATHER,
};

/// The patterns of `Finish::SCREEN`.
enum class ScreenPattern : std::uint32_t {
    GAUGES,
    MAP,
};

[[nodiscard]] constexpr Dress dressOf(CabinPattern pattern) noexcept {
    return {Finish::CABIN, static_cast<std::uint32_t>(pattern)};
}

[[nodiscard]] constexpr Dress dressOf(SeatPattern pattern) noexcept {
    return {Finish::SEAT, static_cast<std::uint32_t>(pattern)};
}

[[nodiscard]] constexpr Dress dressOf(ScreenPattern pattern) noexcept {
    return {Finish::SCREEN, static_cast<std::uint32_t>(pattern)};
}

/// How the place of the driver is laid out.
enum class CabinKind : std::uint32_t {
    CAR,
    /// Hugs its driver, with a lever for the brake.
    SPORT,
    /// Upright and sturdy, with knobs and handles to hold on to.
    RUGGED,
    /// The cab of a van or a lorry: a flat floor, the gear lever on the dashboard and a bench for two passengers.
    CAB,
};

[[nodiscard]] constexpr CabinKind cabinKindOf(BodyStyle style) noexcept {
    switch (style) {
        case BodyStyle::COUPE:
            return CabinKind::SPORT;
        case BodyStyle::OFF_ROADER:
        case BodyStyle::PICKUP:
            return CabinKind::RUGGED;
        case BodyStyle::VAN:
        case BodyStyle::LORRY:
            return CabinKind::CAB;
        case BodyStyle::SALOON:
        case BodyStyle::HATCHBACK:
        case BodyStyle::ESTATE:
        case BodyStyle::COUNT:
            break;
    }
    return CabinKind::CAR;
}

}  // namespace MakersDozen::Vehicles
