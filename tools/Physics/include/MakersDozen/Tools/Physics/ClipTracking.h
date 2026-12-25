#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Physics/RagdollFit.h"

namespace MakersDozen::Tools::Physics {

/// What a clip may ask of a body before `checkTracking` flags it. Starting values.
struct TrackingLimits {
    /// The largest angle, in radians, between a joint of the ragdoll and the same joint of the clip.
    double m_angle = 0.7;
    /// The same for a part of one leg while it touches the other leg: legs that pass through each other.
    double m_crossedLegs = 0.25;
    /// The largest share of the clip a joint's motor may spend at its full torque.
    double m_motorShare = 0.3;
    /// How deep, in metres, a part other than a foot may be under the floor.
    double m_sunk = 0.08;
    /// How much longer than a thrown body, in seconds, the clip may stay off the ground.
    double m_flight = 0.15;
    /// The largest angle, in radians, between where a planted foot points and where the pelvis faces, seen from above.
    double m_footTurn = 1.6;
    /// How far, in metres, the centre of mass of a body standing still may be outside what it stands on.
    double m_balance = 0.12;
};

/// How well one part of the ragdoll follows the clip.
struct PartTracking {
    /// The part's name (`RagdollBody::m_name`).
    std::string m_name;
    /// The largest angle, in radians, between its joint and the clip's, and when that was, in seconds; 0 for the root
    /// part, which moves along the clip.
    double m_angle = 0.0;
    double m_seconds = 0.0;
    /// The parts it touched at that moment.
    std::vector<std::string> m_touching{};
    /// How long its joint's motor gave its full torque, in seconds.
    double m_motorSeconds = 0.0;
    /// How deep, in metres, the clip puts it under the floor; not measured for the feet, whose toes bend and whose
    /// bodies do not.
    double m_sunk = 0.0;
};

/// Two parts that touched while the clip played, and for how long, in seconds.
struct PartTouch {
    std::string m_first;
    std::string m_second;
    double m_seconds = 0.0;
};

/// What `checkTracking` found.
struct TrackingReport {
    /// One entry per body of the ragdoll, in its order.
    std::vector<PartTracking> m_parts;
    /// The pairs of parts that touched, leaving out those that touch in the rest pose too.
    std::vector<PartTouch> m_touches;
    /// The flight that lasts longest beyond that of a thrown body with the same rise and fall, how long it lasts and
    /// how long the thrown body's would, in seconds; zero when the clip never leaves the ground.
    double m_flightSeconds = 0.0;
    double m_thrownSeconds = 0.0;
    /// The largest angle, in radians, between where a planted foot points and where the upright pelvis faces.
    double m_footTurn = 0.0;
    /// The furthest, in metres, the centre of mass of the body gets from above what it stands on, while it stands
    /// still.
    double m_balance = 0.0;
    /// One sentence for each limit the clip breaks, naming the part and the time; empty when it breaks none.
    std::vector<std::string> m_flags;
};

/// Plays `clip`, fitted to `skeleton`, once through the character's `ragdoll` at 60 steps a second, with its root moved
/// along the clip and every joint driven by its motor, and reports where the bodies cannot follow. What the clip asks
/// of the flat floor at height 0 is measured on the clip itself: flight, feet, balance and parts that sink into it.
/// Fails with `INVALID_ARGUMENT` when the clip has fewer than two frames or is not one of `skeleton`, and with
/// `INVALID_DATA` when the ragdoll cannot be made.
[[nodiscard]] Common::ToolResult<TrackingReport> checkTracking(
    const Motion::FittedClip& clip,
    const Character::Skeleton& skeleton,
    const Ragdoll& ragdoll,
    const TrackingLimits& limits = {});

/// The JSON of `report`: `parts` with `name`, `angle`, `seconds`, `touching`, `motorSeconds` and `sunk`; `touches`
/// with `parts` and `seconds`; `flightSeconds`, `thrownSeconds`, `footTurn`, `balance` and `flags`.
[[nodiscard]] nlohmann::json trackingJson(const TrackingReport& report);

}  // namespace MakersDozen::Tools::Physics
