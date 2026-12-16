#pragma once

#include <string_view>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// Reads an Acclaim skeleton (ASF) and one of its motions (AMC), as the CMU motion capture database stores them, with
/// `frameSeconds` between frames (AMC files do not say; CMU's are 1/120 s). The root becomes joint 0 and each bone a
/// joint at its start, in the order of the hierarchy; each bone without children also gets a joint at its end, named
/// after it with `_end` added. A bone's rotation in a frame is `C * M * C^-1`, where `C` is its `axis` frame and `M`
/// its degrees of freedom, both composed in the axis order given (`XYZ` gives Rz * Ry * Rx). Lengths stay in the file's
/// units. Fails with `INVALID_DATA` naming what is wrong when either text does not follow the format, a bone has a
/// degree of freedom other than a rotation, or a frame lacks a bone.
[[nodiscard]] Common::ToolResult<MotionTake>
readAsfAmc(std::string_view asf, std::string_view amc, double frameSeconds);

}  // namespace MakersDozen::Tools::Motion
