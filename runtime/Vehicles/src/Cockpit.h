#pragma once

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// The place of a pilot beneath a canopy: the opening in the fuselage, the glass over it and the room below.
class Cockpit final {
public:
    /// `canopy` is that of `aircraft`, whose fuselage has no opening where its cabins are not built.
    Cockpit(AircraftDraft& aircraft, const CanopyPlan& canopy);

    /// The fuselage between the places `rear` and `front` along the aircraft, which has the opening between them.
    void addFuselage(MeshDraft& draft, float rear, float front, std::size_t along, std::size_t around, Dress dress);
    /// The glass with its frames, in the colour of `frame`.
    void addGlass(Dress frame);
    /// The walls and the floor below the opening, a seat for each who sits there, and what they look at and steer with.
    void addRoom();

private:
    /// How far around the fuselage the left edge of the opening is, in turns.
    [[nodiscard]] float edgeAt(float along) const;
    /// The glass, `across` from 0 at the left edge to 1 at the right one.
    [[nodiscard]] SheetPoint glassAt(float across, float along, float proud = 0.0f) const;
    [[nodiscard]] Junk::Core::Vec3 pointAt(float across, float along) const;
    void addPane(MeshDraft& draft, float rear, float front, std::size_t along);
    void addBow(MeshDraft& draft, float along, float wide, Dress frame, float proud);
    /// The frame along the lower edges of the glass.
    void addSill(MeshDraft& draft, float rear, float front, Dress frame);
    void addSeat(MeshDraft& draft, const Junk::Core::Vec3& hips);

    AircraftDraft& m_aircraft;
    const Fuselage& m_fuselage;
    const CanopyPlan& m_canopy;
};

}  // namespace MakersDozen::Vehicles
