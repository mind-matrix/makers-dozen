#pragma once

#include <vector>

#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/TrackPlace.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::CharacterCreator {

/// How a test ground is laid out: a vehicle at the start of its own course, and beside it, on the side where one gets
/// in, obstacles for a character. For a vehicle that floats those stand on a pier.
struct GroundPlan {
    Driving::TrackPlace m_place = Driving::TrackPlace::ROAD;
    Junk::Core::Transform m_vehicle{};
    /// Where the character starts.
    Junk::Animation::Standing m_start{};
    /// Where the character gets in, when the vehicle is not close enough to land to step into it.
    Junk::Animation::Standing m_landing{};
    bool m_isOutOfReach = false;
    /// Where the weapon lies, and what to shoot at.
    Driving::Obstacle m_table{};
    std::vector<Driving::Obstacle> m_targets{};
    /// All that stands there, for `Driving::Course::setUp`, and the corners of the shore.
    std::vector<Driving::Obstacle> m_obstacles{};
    std::vector<Junk::Core::Vec3> m_shore{};
};

[[nodiscard]] GroundPlan groundPlanFor(const Vehicles::VehicleRecipe& recipe);

}  // namespace MakersDozen::CharacterCreator
