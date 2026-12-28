#pragma once

#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Where the back of a seat turns, from the hips of whom it carries.
inline constexpr Junk::Core::Vec3 SEAT_HINGE{0.0f, -0.06f, -0.17f};

/// A seat for one or, when it is wide, for more people.
struct SeatPlan {
    /// The hips of whom it carries, or the middle between them.
    Junk::Core::Vec3 m_hips{};
    float m_halfWide = 0.25f;
    /// How far its back leans back, in radians, and how high it is against the usual height.
    float m_lean = 0.3f;
    float m_tall = 1.0f;
    /// How far the sides of the cushion and of the back stand out to hold a body, in metres.
    float m_bolster = 0.04f;
    std::size_t m_headRests = 1;
    /// How high the floor below it is.
    float m_floor = 0.0f;
    /// Whether it is on rails, with its own shell behind the back.
    bool m_isApart = true;
};

void addSeat(MeshDraft& draft, const SeatPlan& plan, const ShapeDetail& detail);

}  // namespace MakersDozen::Vehicles
