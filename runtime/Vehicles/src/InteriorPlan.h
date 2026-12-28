#pragma once

#include "CabinDress.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// Where the people and the controls inside a vehicle are.
struct InteriorPlan {
    CabinKind m_kind = CabinKind::CAR;
    /// 1 where the driver sits at the left and -1 at the right.
    float m_side = 1.0f;
    /// The hips of the driver and of the front passenger, and how far the backs of their seats lean back, in radians.
    Junk::Core::Vec3 m_driver{};
    Junk::Core::Vec3 m_passenger{};
    float m_frontLean = 0.0f;
    /// Half the width of a front seat.
    float m_seatHalf = 0.25f;
    /// The middle of the back seat, when there is one, how far its back leans, and how far it reaches to each side.
    Junk::Core::Vec3 m_backSeat{};
    float m_backLean = 0.0f;
    float m_backReach = 0.0f;
    /// How high the backs of all seats are, against the usual height.
    float m_backHeight = 1.0f;
    bool m_hasBackSeat = false;
    /// The middle of the steering wheel, the way its column points, towards the driver, and its radius.
    Junk::Core::Vec3 m_steeringWheel{};
    Junk::Core::Vec3 m_column{};
    float m_wheelRadius = 0.185f;
    /// How high the floor and the top of the dashboard are.
    float m_floor = 0.0f;
    float m_dashTop = 0.0f;
    /// Along the vehicle: the wall between the engine and the cabin, the edge of the dashboard above the knees, and the
    /// wall behind the seats, or the end of the cargo room where there is none.
    float m_bulkhead = 0.0f;
    float m_dashEdge = 0.0f;
    float m_end = 0.0f;
    /// Whether there is a wall between the seats and the cargo room.
    bool m_hasPartition = false;
    /// How far the floor reaches to each side.
    float m_half = 0.0f;
    /// How far the room between the rear wheels does.
    float m_besideWheels = 0.0f;
};

[[nodiscard]] InteriorPlan interiorOf(const VehicleRecipe& recipe, const VehicleFrame& frame);

}  // namespace MakersDozen::Vehicles
