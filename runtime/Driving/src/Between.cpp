#include "Between.h"

#include <cmath>
#include <cstddef>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

using Junk::Core::Transform;

Transform between(const Transform& from, const Transform& to, float share) {
    return {
        .translation = lerp(from.translation, to.translation, share),
        .rotation = slerp(from.rotation, to.rotation, share)};
}

Vehicles::BoatPlace between(const Vehicles::BoatPlace& from, const Vehicles::BoatPlace& to, float share) {
    using Vehicles::BoatPlace;
    using Vehicles::OarPlace;
    BoatPlace place;
    for (float BoatPlace::*const part :
         {&BoatPlace::m_steer,
          &BoatPlace::m_propeller,
          &BoatPlace::m_boom,
          &BoatPlace::m_jib,
          &BoatPlace::m_mainFill,
          &BoatPlace::m_jibFill}) {
        place.*part = std::lerp(from.*part, to.*part, share);
    }
    for (std::size_t side = 0; side < place.m_oars.size(); ++side) {
        for (float OarPlace::*const part :
             {&OarPlace::m_sweep, &OarPlace::m_dip, &OarPlace::m_feather, &OarPlace::m_lift}) {
            place.m_oars[side].*part = std::lerp(from.m_oars[side].*part, to.m_oars[side].*part, share);
        }
    }
    return place;
}

}  // namespace MakersDozen::Driving
