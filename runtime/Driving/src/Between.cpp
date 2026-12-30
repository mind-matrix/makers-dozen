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

Vehicles::AircraftPlace between(const Vehicles::AircraftPlace& from, const Vehicles::AircraftPlace& to, float share) {
    using Vehicles::AircraftPlace;
    using Vehicles::SpinPlace;
    const auto turned = [&](const SpinPlace& before, const SpinPlace& now) {
        return SpinPlace{.m_turned = std::lerp(before.m_turned, now.m_turned, share), .m_isFast = now.m_isFast};
    };
    AircraftPlace place{
        .m_rotor = turned(from.m_rotor, to.m_rotor), .m_tailRotor = turned(from.m_tailRotor, to.m_tailRotor)};
    for (std::size_t side = 0; side < place.m_propellers.size(); ++side) {
        place.m_propellers[side] = turned(from.m_propellers[side], to.m_propellers[side]);
    }
    for (float AircraftPlace::*const part :
         {&AircraftPlace::m_lean,
          &AircraftPlace::m_leanLeft,
          &AircraftPlace::m_ailerons,
          &AircraftPlace::m_elevators,
          &AircraftPlace::m_rudder,
          &AircraftPlace::m_flaps,
          &AircraftPlace::m_fold}) {
        place.*part = std::lerp(from.*part, to.*part, share);
    }
    return place;
}

}  // namespace MakersDozen::Driving
