#pragma once

#include <array>
#include <optional>
#include <vector>

#include "BoatHull.h"
#include "Fuselage.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "Wing.h"

namespace MakersDozen::Vehicles {

/// Where things are along and above an aircraft: a designer counts stations in metres back from the nose, and heights
/// from the ground or from the keel.
struct Stations {
    /// Where the nose is.
    float m_nose = 0.0f;
    /// How much longer the aircraft is than usual, which all goes in between these two stations.
    float m_longer = 0.0f;
    float m_from = 0.0f;
    float m_to = 1.0f;
    /// How much higher everything is.
    float m_lift = 0.0f;

    /// How far ahead of the middle of the aircraft `station` is.
    [[nodiscard]] float along(float station) const noexcept;
    [[nodiscard]] Junk::Core::Vec3 at(float aside, float height, float station) const noexcept;
};

/// A leg of an undercarriage.
struct GearLeg {
    /// Its upper end, around which it folds, and the middle between its wheels.
    Junk::Core::Vec3 m_hinge{};
    Junk::Core::Vec3 m_axle{};
    float m_radius = 0.05f;
    /// Around what and how far it folds, in radians.
    Junk::Core::Vec3 m_axis{1.0f, 0.0f, 0.0f};
    float m_fold = 1.6f;
    /// How far each of two tyres is from the middle between them; 0 for a single one.
    float m_apart = 0.0f;
    /// Where the brace that keeps it upright meets the body.
    Junk::Core::Vec3 m_brace{};

    /// Makes it fold so that it points along `way` and the axle of its wheels along `axle`.
    void foldTo(const Junk::Core::Vec3& way, const Junk::Core::Vec3& axle) noexcept;
};

/// A piece of a wing or a tail that turns: where it is along the span, and where its hinge is along the chord.
struct Flap {
    Part m_part = Part::BODY;
    float m_first = 0.0f;
    float m_last = 1.0f;
    float m_hinge = 0.75f;
};

/// A door in the left side of a fuselage: its outline and those of its windows, as `Fuselage::laying` has them, and
/// how it opens.
struct DoorPlan {
    Part m_part = Part::DOOR_FRONT_LEFT;
    Outline m_outline{};
    std::vector<Outline> m_windows{};
    Junk::Core::Vec3 m_pivot{};
    Junk::Core::Vec3 m_axis{0.0f, -1.0f, 0.0f};
    float m_widest = 1.4f;
    Junk::Core::Vec3 m_slide{};
    /// Whether there is one at the right too.
    bool m_isPair = true;
};

/// The glass over a pilot who sits beneath it, and the opening in the top of the fuselage that it covers.
struct CanopyPlan {
    /// Where the opening ends along the aircraft.
    float m_rear = 0.0f;
    float m_front = 1.0f;
    /// Half its width, and how far the glass rises above its edges.
    float m_halfWide = 0.4f;
    float m_rise = 0.5f;
    /// Where the glass is highest: 0 at its rear end and 1 at its front.
    float m_highest = 0.5f;
    /// Where the piece that opens ends; what is ahead of it and behind it stays.
    float m_first = 0.0f;
    float m_last = 1.0f;
    Junk::Core::Vec3 m_hinge{};
};

/// The bay of the front leg in the underside, with a door at each side.
struct BayPlan {
    /// Where it ends along the aircraft.
    float m_rear = 0.0f;
    float m_front = 1.0f;
    float m_halfWide = 0.25f;
    /// The rear and the front end of the edge that the left door hangs on.
    std::array<Junk::Core::Vec3, 2> m_hinge{};

    /// How the left door folds, as a leg does.
    [[nodiscard]] GearLeg door() const noexcept;
};

/// Where everything is on an aircraft. What there are two of is at its left.
struct AircraftPlan {
    VehicleFrame m_frame{};
    Stations m_stations{};
    Fuselage m_fuselage;
    /// Absent on a helicopter.
    std::optional<Wing> m_wing{};
    Wing m_tailplane;
    /// The one in the middle, or the left one of two.
    Wing m_fin;
    /// What turns on the left wing, on the left half of the tailplane and on the fin.
    std::vector<Flap> m_wingFlaps{};
    Flap m_elevator{Part::ELEVATOR_LEFT, 0.05f, 0.95f, 0.70f};
    Flap m_rudder{Part::RUDDER, 0.12f, 0.92f, 0.70f};
    bool m_hasTwoFins = false;
    /// Whether each half of the tailplane turns as a whole, around its own middle.
    bool m_turnsTailplane = false;
    std::vector<DoorPlan> m_doors{};
    std::optional<CanopyPlan> m_canopy{};
    /// The one below the front of the fuselage, and the left main one.
    GearLeg m_frontLeg{};
    BayPlan m_frontBay{};
    /// What brings a fighter with one engine its air, under its fuselage.
    std::optional<Fuselage> m_duct{};
    GearLeg m_mainLeg{};
    /// The left or only engine: the middle of its opening or of its propeller.
    Junk::Core::Vec3 m_engine{};
    /// The float below the left wing, or the hull.
    std::optional<BoatHull> m_hull{};
    /// The float below the tip of the left wing.
    std::optional<BoatHull> m_tipFloat{};
    /// Where the hips of the pilot are, and those of who sits beside or behind.
    Junk::Core::Vec3 m_pilot{};
    Junk::Core::Vec3 m_passenger{};
    /// How high the floor of the cabin is.
    float m_floor = 0.0f;
    /// How much wider and higher the fuselage is than usual.
    float m_wide = 1.0f;
};

[[nodiscard]] AircraftPlan aircraftPlanOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
