#pragma once

#include "BoatHull.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

/// A sail behind a mast, amidships.
struct MainSailPlan {
    /// Its lower corner at the mast.
    Junk::Core::Vec3 m_tack{};
    float m_hoist = 5.0f;
    float m_foot = 2.5f;
    /// How wide it is at its upper end, and how far its rear edge bulges.
    float m_head = 0.1f;
    float m_roach = 0.2f;
};

/// A sail ahead of a mast, amidships.
struct JibPlan {
    /// Its corner at the bow, and its upper one at the mast.
    Junk::Core::Vec3 m_tack{};
    Junk::Core::Vec3 m_head{};
    /// Its third one.
    Junk::Core::Vec3 m_clew{};
};

/// The mast of a boat with all that it carries.
struct RigPlan {
    Junk::Core::Vec3 m_foot{};
    Junk::Core::Vec3 m_top{};
    /// Half as thick as the mast is across and along the boat.
    float m_across = 0.03f;
    float m_along = 0.04f;
    MainSailPlan m_main{};
    JibPlan m_jib{};
    /// Where the left shroud is fixed to the hull.
    Junk::Core::Vec3 m_shroud{};
    /// How high the shrouds and the stay at the bow meet the mast.
    float m_hounds = 4.5f;
    /// Whether a stay holds the mast from the stern.
    bool m_hasBackstay = false;
    /// Where the ropes that hold the boom amidships are fixed to the boat, and where to the boom.
    Junk::Core::Vec3 m_sheetFoot{};
    Junk::Core::Vec3 m_sheetHead{};
};

/// Where everything is on a boat.
struct BoatPlan {
    VehicleFrame m_frame{};
    BoatHull m_hull;
    /// The height of what one stands on inside, and how thick the hull is.
    float m_floor = 0.0f;
    float m_shell = 0.02f;
    /// How far the deck rises towards its middle.
    float m_crown = 0.0f;
    /// The bracket that holds an outboard motor on the stern, and how large the motor is against one of 115 hp.
    Junk::Core::Vec3 m_motor{};
    float m_motorSize = 1.0f;
    /// The middle of the steering wheel or the handlebars, and the axis they turn around, upwards.
    Junk::Core::Vec3 m_helm{};
    Junk::Core::Vec3 m_helmAxis{0.0f, 1.0f, 0.0f};
    /// Where the left oar rests on the hull, and how long the oars are.
    Junk::Core::Vec3 m_rowlock{};
    float m_oarLength = 2.4f;
    /// The hinges of the rudder on the stern: the upper end of their axis, and the way that points.
    Junk::Core::Vec3 m_rudder{};
    Junk::Core::Vec3 m_rudderAxis{0.0f, 1.0f, 0.0f};
    RigPlan m_rig{};

    /// How high the deck is, `aside` from the middle and `place` ahead of that of the boat.
    [[nodiscard]] float deckAt(float aside, float place) const;
};

[[nodiscard]] BoatPlan boatPlanOf(const VehicleRecipe& recipe);

}  // namespace MakersDozen::Vehicles
