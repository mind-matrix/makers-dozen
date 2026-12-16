#pragma once

#include <string_view>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// Reads the text of a Biovision hierarchy (BVH) file: its joints, offsets and channels, and the frames of its motion.
/// Rotation channels are in degrees and compose in the order listed (`Zrotation Xrotation Yrotation` gives
/// Rz * Rx * Ry); position channels give the joint's translation from its parent in place of its offset. Each
/// `End Site` becomes a joint named after its parent with `_end` added, so that every bone has an end. Fails with
/// `INVALID_DATA` naming what is wrong when the text does not follow the format or a frame has too few values.
[[nodiscard]] Common::ToolResult<MotionTake> readBvh(std::string_view text);

}  // namespace MakersDozen::Tools::Motion
