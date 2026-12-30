#include "BoatsInWater.h"

#include <optional>

#include "MakersDozen/Driving/BoatOnWater.h"

namespace MakersDozen::VehicleCreator {

void BoatsInWater::add(const Vehicles::Vehicle& boat, const Vehicles::VehiclePlace& place) {
    if (const std::optional<Water::HullOpening> room = Driving::openingOf(boat.frame(), place.m_body);
        room.has_value()) {
        m_openings.push_back(*room);
    }
    m_mirrors.push_back(Driving::mirrorOf(boat.recipe(), boat.frame(), boat.rig(), place));
}

}  // namespace MakersDozen::VehicleCreator
