#include "FlightDriving.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Water/Foil.h"

namespace MakersDozen::Driving {
namespace {

using Vehicles::BodyStyle;
using Vehicles::VehicleRecipe;

constexpr float GRAVITY = 9.81f;
constexpr float KILOMETRES_AN_HOUR = 3.6f;
constexpr std::size_t FIRST = static_cast<std::size_t>(BodyStyle::LIGHT_HELICOPTER);
/// How many times the top speed is brought closer to where the engines and the air are even.
constexpr int ROOT_STEPS = 8;

constexpr std::array<FlightDriving, static_cast<std::size_t>(BodyStyle::COUNT) - FIRST> STYLES{{
    {.m_topSpeed = 245.0f,
     .m_thrust = 30.9e3f,
     .m_fades = 0.0f,
     .m_banks = 0.42f,
     .m_agility = 2.6f,
     .m_sag = 0.06f,
     .m_spooling = 0.9f,
     .m_turning = 41.3f},
    {.m_topSpeed = 295.0f,
     .m_thrust = 107.0e3f,
     .m_fades = 0.0f,
     .m_banks = 0.42f,
     .m_agility = 1.9f,
     .m_sag = 0.16f,
     .m_spooling = 0.7f,
     .m_turning = 27.0f},
    {.m_topSpeed = 650.0f,
     .m_thrust = 240.0e3f,
     .m_fades = 0.7f,
     .m_slowest = 55.0f,
     .m_mostAngle = 0.21f,
     .m_climbs = 0.24f,
     .m_banks = 0.60f,
     .m_mostLoad = 2.0f,
     .m_agility = 1.1f,
     .m_sag = 0.22f,
     .m_spooling = 0.7f,
     .m_turning = 250.0f},
    {.m_topSpeed = 520.0f,
     .m_thrust = 88.0e3f,
     .m_fades = 1.8f,
     .m_slowest = 46.0f,
     .m_mostAngle = 0.22f,
     .m_climbs = 0.20f,
     .m_banks = 0.65f,
     .m_mostLoad = 2.0f,
     .m_agility = 1.3f,
     .m_sag = 0.18f,
     .m_spooling = 1.0f,
     .m_turning = 107.0f},
    {.m_topSpeed = 1470.0f,
     .m_thrust = 129.0e3f,
     .m_fades = 0.4f,
     .m_slowest = 58.0f,
     .m_mostAngle = 0.42f,
     .m_climbs = 1.05f,
     .m_banks = 1.32f,
     .m_mostLoad = 8.0f,
     .m_leastLoad = -1.5f,
     .m_agility = 3.2f,
     .m_sag = 0.12f,
     .m_spooling = 1.4f,
     .m_turning = 1000.0f},
    {.m_topSpeed = 1400.0f,
     .m_thrust = 178.0e3f,
     .m_fades = 0.4f,
     .m_slowest = 56.0f,
     .m_mostAngle = 0.50f,
     .m_climbs = 0.95f,
     .m_banks = 1.30f,
     .m_mostLoad = 7.0f,
     .m_leastLoad = -1.5f,
     .m_agility = 2.9f,
     .m_sag = 0.15f,
     .m_spooling = 1.4f,
     .m_turning = 1000.0f},
    {.m_topSpeed = 250.0f,
     .m_thrust = 10.2e3f,
     .m_fades = 2.2f,
     .m_slowest = 23.5f,
     .m_mostAngle = 0.24f,
     .m_climbs = 0.22f,
     .m_banks = 0.80f,
     .m_mostLoad = 2.5f,
     .m_agility = 1.9f,
     .m_spooling = 1.8f,
     .m_turning = 241.0f},
    {.m_topSpeed = 345.0f,
     .m_thrust = 66.0e3f,
     .m_fades = 1.9f,
     .m_slowest = 33.0f,
     .m_mostAngle = 0.23f,
     .m_climbs = 0.20f,
     .m_banks = 0.65f,
     .m_mostLoad = 2.0f,
     .m_agility = 1.3f,
     .m_spooling = 1.2f,
     .m_turning = 126.0f},
}};

float usualSpeedOf(BodyStyle style) {
    return flightDrivingOf(style).m_topSpeed / KILOMETRES_AN_HOUR;
}

}  // namespace

const FlightDriving& flightDrivingOf(BodyStyle style) noexcept {
    const auto index = static_cast<std::size_t>(style);
    return STYLES[index < FIRST ? 0 : index - FIRST];
}

float thrustAt(const VehicleRecipe& recipe, float speed) {
    const FlightDriving& style = flightDrivingOf(recipe.m_body);
    const float stronger = powerOf(recipe) / powerOf({.m_body = recipe.m_body});
    return stronger * style.m_thrust / (1.0f + style.m_fades * std::abs(speed) / usualSpeedOf(recipe.m_body));
}

float flightDragOf(BodyStyle style) {
    const float speed = usualSpeedOf(style);
    const float push = Vehicles::isHelicopter(style)
                           ? massOf({.m_body = style}) * GRAVITY * std::tan(0.5f * flightDrivingOf(style).m_banks)
                           : thrustAt({.m_body = style}, speed);
    return push / (speed * speed);
}

float flightSpeedOf(const VehicleRecipe& recipe) {
    const float usual = usualSpeedOf(recipe.m_body);
    const float stronger = powerOf(recipe) / powerOf({.m_body = recipe.m_body});
    if (Vehicles::isHelicopter(recipe.m_body)) {
        return usual * std::cbrt(stronger);
    }
    const float drag = flightDragOf(recipe.m_body);
    float speed = usual;
    for (int step = 0; step < ROOT_STEPS; ++step) {
        speed = 0.5f * (speed + std::sqrt(thrustAt(recipe, speed) / drag));
    }
    return speed;
}

float mostLiftOf(BodyStyle style) {
    const Vehicles::VehicleFrame frame = Vehicles::frameOf({.m_body = style});
    const float slowest = flightDrivingOf(style).m_slowest;
    const float pressure = 0.5f * Water::AIR_DENSITY * slowest * slowest;
    return frame.m_aircraft.m_load * GRAVITY / (pressure * std::max(frame.m_aircraft.m_wingArea, 1.0f));
}

}  // namespace MakersDozen::Driving
