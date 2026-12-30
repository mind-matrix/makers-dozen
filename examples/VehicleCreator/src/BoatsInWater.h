#pragma once

#include <vector>

#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "MakersDozen/Water/HullMirror.h"
#include "MakersDozen/Water/HullOpening.h"

namespace MakersDozen::VehicleCreator {

/// What the water is drawn around in one picture.
struct BoatsInWater {
    std::vector<Water::HullOpening> m_openings{};
    std::vector<Water::HullMirror> m_mirrors{};

    /// Adds `boat`, which is shown at `place`.
    void add(const Vehicles::Vehicle& boat, const Vehicles::VehiclePlace& place);
};

}  // namespace MakersDozen::VehicleCreator
