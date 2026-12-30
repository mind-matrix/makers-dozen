#pragma once

#include <vector>

#include "FuselageDress.h"
#include "Seat.h"

namespace MakersDozen::Vehicles {

/// The cabin of an aircraft that one looks into: the skin around it with its windows, its doors and its floor. What is
/// at the left has its mirror image at the right.
struct CabinPlan {
    /// The left half of the painted skin.
    Outline m_skin{};
    /// The windows in it, and the left half of the windscreen where that is ahead of the skin.
    std::vector<Outline> m_panes{};
    Outline m_windscreen{};
    /// Where the room ends along the aircraft.
    float m_rear = 0.0f;
    float m_front = 1.0f;
    /// How high the floor is.
    float m_floor = 0.0f;
    Dress m_dress = SMALL_SHEETS;
    Dress m_inside = own(0x8F9498);
};

/// Builds the cabin of `plan` with the doors of the aircraft in `fuselage`. A far one has dark panes and no room.
void addCabin(AircraftDraft& aircraft, const Fuselage& fuselage, const CabinPlan& plan);

/// A seat on the floor of the cabin.
void addCabinSeat(AircraftDraft& aircraft, const SeatPlan& plan);

/// What two pilots who sit side by side look at and steer with, ahead of their hips.
struct FlightDeck {
    /// The middle of the board.
    Junk::Core::Vec3 m_board{};
    float m_halfWide = 0.45f;
    float m_halfHigh = 0.18f;
    std::size_t m_screens = 3;
    float m_floor = 0.0f;
    /// Whether each has a lever at the left that lifts the aircraft.
    bool m_hasLevers = false;
};
void addFlightDeck(AircraftDraft& aircraft, const FlightDeck& deck);

}  // namespace MakersDozen::Vehicles
