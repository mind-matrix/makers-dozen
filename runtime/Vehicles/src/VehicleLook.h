#pragma once

#include <cstdint>
#include <vector>

#include "Junk/Core/Vec4.h"
#include "MakersDozen/Vehicles/DentField.h"
#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// Where what the shaders look up about a vehicle is in its row; the same as in `VehicleTable.slang`.
struct LookColumns {
    static constexpr std::uint32_t LAMPS = 58;
    static constexpr std::uint32_t SIGNALS = 59;
    static constexpr std::uint32_t LATTICE = 62;
    static constexpr std::uint32_t DENTS = 64;
    static constexpr std::uint32_t COUNT = DENTS + DentField::ACROSS * DentField::UP * DentField::ALONG;
};

/// How brightly each lamp of a vehicle shines, from 0 to 1.
struct LampLevels {
    float m_head = 0.0f;
    float m_tail = 0.0f;
    float m_brake = 0.0f;
    float m_reverse = 0.0f;
    float m_left = 0.0f;
    float m_right = 0.0f;
    float m_beaconLeft = 0.0f;
    float m_beaconRight = 0.0f;
    float m_work = 0.0f;

    friend constexpr bool operator==(const LampLevels&, const LampLevels&) = default;
};

/// The columns of a vehicle's row before `LookColumns::LATTICE`: how it takes the light. `own` tells vehicles that are
/// otherwise the same apart, from 0 to 1.
[[nodiscard]] std::vector<Junk::Core::Vec4>
lookOf(const VehicleRecipe& recipe, const VehicleFrame& frame, const LampLevels& lamps, float own);

/// The columns of a vehicle's row from `LookColumns::LATTICE` on: how it is bent.
[[nodiscard]] std::vector<Junk::Core::Vec4> bendsOf(const DentField& dents);

}  // namespace MakersDozen::Vehicles
