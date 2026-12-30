#include "BoatDriving.h"

#include <array>
#include <cstddef>

namespace MakersDozen::Driving {
namespace {

using Vehicles::BodyStyle;

constexpr std::size_t FIRST = static_cast<std::size_t>(BodyStyle::ROWING_BOAT);

constexpr std::array<BoatDriving, static_cast<std::size_t>(BodyStyle::LIGHT_HELICOPTER) - FIRST> STYLES{{
    {.m_efficiency = 0.65f,
     .m_wash = 1.0f,
     .m_steadies = 1.2f,
     .m_massHeight = 0.18f,
     .m_crew = 80.0f,
     .m_lean = 0.15f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.006f, .m_waves = 0.08f, .m_waveSpeed = 2.6f},
     .m_topSpeed = 1.72f},
    {.m_efficiency = 0.65f,
     .m_wash = 1.0f,
     .m_steadies = 1.0f,
     .m_massHeight = 0.12f,
     .m_crew = 78.0f,
     .m_lean = 0.12f,
     .m_nature = {.m_lift = 0.6f, .m_friction = 0.005f, .m_waves = 0.07f, .m_waveSpeed = 3.0f},
     .m_topSpeed = 2.15f},
    {.m_efficiency = 0.50f,
     .m_wash = 9.0f,
     .m_widestSteer = 0.42f,
     .m_skeg = 0.03f,
     .m_steadies = 3.5f,
     .m_massHeight = 0.18f,
     .m_crew = 80.0f,
     .m_lean = 0.25f,
     .m_banks = 0.50f,
     .m_trims = 0.18f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.0030f, .m_waves = 0.12f, .m_waveSpeed = 3.6f},
     .m_topSpeed = 26.0f},
    {.m_efficiency = 0.52f,
     .m_wash = 7.0f,
     .m_widestSteer = 0.52f,
     .m_skeg = 0.05f,
     .m_steadies = 3.0f,
     .m_massHeight = 0.18f,
     .m_crew = 90.0f,
     .m_lean = 0.25f,
     .m_banks = 0.32f,
     .m_trims = 0.05f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.0030f, .m_waves = 0.12f, .m_waveSpeed = 3.6f},
     .m_topSpeed = 17.5f},
    {.m_efficiency = 0.58f,
     .m_wash = 7.0f,
     .m_widestSteer = 0.52f,
     .m_skeg = 0.07f,
     .m_steadies = 3.0f,
     .m_massHeight = 0.18f,
     .m_crew = 160.0f,
     .m_lean = 0.25f,
     .m_banks = 0.36f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.0028f, .m_waves = 0.12f, .m_waveSpeed = 4.2f},
     .m_topSpeed = 17.5f},
    {.m_widestSteer = 0.60f,
     .m_steadies = 0.8f,
     .m_massHeight = 0.22f,
     .m_crew = 150.0f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.0045f, .m_waves = 0.08f, .m_waveSpeed = 3.4f},
     .m_topSpeed = 2.42f},
    {.m_widestSteer = 0.60f,
     .m_steadies = 0.8f,
     .m_massHeight = 0.30f,
     .m_crew = 150.0f,
     .m_nature = {.m_lift = 0.5f, .m_friction = 0.0040f, .m_waves = 0.04f, .m_waveSpeed = 4.5f},
     .m_topSpeed = 4.10f},
    {.m_widestSteer = 0.60f,
     .m_steadies = 0.5f,
     .m_massHeight = -0.16f,
     .m_crew = 240.0f,
     .m_nature = {.m_lift = 0.7f, .m_friction = 0.0045f, .m_waves = 0.10f, .m_waveSpeed = 3.7f},
     .m_topSpeed = 1.97f},
}};

}  // namespace

const BoatDriving& boatDrivingOf(BodyStyle style) noexcept {
    const auto index = static_cast<std::size_t>(style);
    return STYLES[index < FIRST ? 0 : index - FIRST];
}

}  // namespace MakersDozen::Driving
