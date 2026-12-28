#pragma once

#include "Hull.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// How thick a door is.
inline constexpr float CARD_DEPTH = 0.075f;

/// A door at the left side: the seams at its front and at its rear, how far up the wall its foot is, and how much of
/// what covers the body belongs to its top.
struct DoorPlace {
    Curve m_first{};
    Curve m_last{};
    float m_foot = 0.16f;
    float m_ledge = 0.07f;
    bool m_isFront = true;
};

/// Lines the inside of a door: with an arm rest, a handle, a pocket and a loudspeaker.
void addDoorCard(MeshDraft& door, const Hull& hull, const DoorPlace& place, const ShapeDetail& detail);

}  // namespace MakersDozen::Vehicles
