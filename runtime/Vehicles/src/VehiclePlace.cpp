#include "MakersDozen/Vehicles/VehiclePlace.h"

#include <cmath>
#include <numbers>

namespace MakersDozen::Vehicles {

VehiclePlace levelPlace(const VehicleFrame& frame, const Junk::Core::Transform& body, float steer, float travelled) {
    VehiclePlace place{.m_body = body};
    for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
        const float roll = std::fmod(travelled / frame.m_axles[axle].m_wheelRadius, 2.0f * std::numbers::pi_v<float>);
        for (const bool isLeft : {true, false}) {
            place.m_wheels[wheelIndex(axle, isLeft)] = {
                .m_middle = frame.wheelMiddle(axle, isLeft),
                .m_steer = frame.m_axles[axle].m_steers ? steer : 0.0f,
                .m_roll = roll};
        }
    }
    return place;
}

}  // namespace MakersDozen::Vehicles
