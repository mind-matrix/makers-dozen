#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// The settings of each cleaning step, all starting values.
struct PreparationOptions {
    TrimOptions m_trim;
    GlitchOptions m_glitch;
    ContactOptions m_contacts;
    SegmentOptions m_segments;
};

/// What preparing one take gave.
struct PreparedTake {
    /// The segments, each followed by its mirror image (named `<segment>_mirror`), at the dataset's frame rate.
    std::vector<MotionClip> m_segments;
    /// Why the whole take was dropped, when it was.
    std::optional<std::string> m_dropped;
    /// How far the take was moved up to stand on the ground, in metres.
    double m_lift = 0.0;
};

/// Turns one take of `source` into dataset segments on `canonical`: retargets it, cuts the calibration pose at its
/// start and end, drops it when a joint moves faster than a body can (a marker glitch), stands it on the ground, labels
/// its foot contacts at the take's own frame rate, resamples it to `DATASET_FRAME_SECONDS`, cuts it into segments at
/// its quietest moments and adds each segment's mirror image. Segments are named `<take>_<index>`, from 0. A take that
/// is dropped or too short for a segment gives none. Fails when the take cannot be retargeted.
[[nodiscard]] Common::ToolResult<PreparedTake> prepareTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    std::string_view takeName,
    const PreparationOptions& options = {});

}  // namespace MakersDozen::Tools::Motion
