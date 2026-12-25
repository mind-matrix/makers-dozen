#pragma once

#include <cstddef>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Motion {

/// Where a foot is over the frames of a clip, and when its heel and its toe touch the ground.
struct FootTrack {
    std::vector<Common::Vec3d> m_ankles;
    std::vector<Common::Vec3d> m_toes;
    std::vector<bool> m_heelTouches;
    std::vector<bool> m_toeTouches;
    /// How high the ankle and the toe are when the foot stands flat.
    double m_ankleHeight = 0.0;
    double m_toeHeight = 0.0;
};

/// What holds a foot in place in one frame: a turn about the vertical through its ankle, in radians, then a move.
struct FootPin {
    double m_turn = 0.0;
    Common::Vec3d m_move{};
};

/// The pins that keep the heel and the toe of `track` each in one place for as long as it touches the ground. While
/// both do, the foot keeps the direction it has on average, and while it rolls the lower one stays where it is; when
/// one of them lifts, the foot goes on from the other. Each pin fades in before and out after the time it holds over
/// `ramp` frames.
[[nodiscard]] std::vector<FootPin> pinFoot(const FootTrack& track, std::size_t ramp);

}  // namespace MakersDozen::Tools::Motion
