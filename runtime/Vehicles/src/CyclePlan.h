#pragma once

#include <cstddef>

#include "CycleParts.h"

namespace MakersDozen::Vehicles {

/// Where on a cycle the things are that its rig points out.
struct CyclePlan {
    /// The left or only head lamp, and whether it turns along with the handlebars.
    Junk::Core::Vec3 m_headLamp{};
    bool m_lampSteers = false;
    Junk::Core::Vec3 m_tailLamp{};
    /// Where the plate is, and what its arm is fixed to; for a cycle that has one.
    bool m_hasPlate = true;
    Junk::Core::Vec3 m_plate{};
    Junk::Core::Vec3 m_plateFoot{};
    /// Where the glass of the left mirror is, and the foot of its stalk; for a cycle that has mirrors.
    bool m_hasMirrors = true;
    bool m_mirrorsSteer = true;
    Junk::Core::Vec3 m_mirror{};
    Junk::Core::Vec3 m_mirrorFoot{};
    /// The front and the rear end of the silencer on the right, how thick it is, and how many there are. A second one
    /// is on the left.
    Junk::Core::Vec3 m_silencer{};
    Junk::Core::Vec3 m_silencerEnd{};
    float m_silencerRadius = 0.05f;
    std::size_t m_silencers = 0;
};

[[nodiscard]] CyclePlan cyclePlanOf(const VehicleRecipe& recipe, const VehicleFrame& frame);

}  // namespace MakersDozen::Vehicles
