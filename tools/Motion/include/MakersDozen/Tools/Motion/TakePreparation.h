#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/ClipLimits.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// The settings of each cleaning step, all starting values.
struct PreparationOptions {
    TrimOptions m_trim;
    GlitchOptions m_glitch;
    /// How much is left out on either side of a glitch, in seconds.
    double m_glitchMargin = 0.25;
    ContactOptions m_contacts;
    SegmentOptions m_segments;
    /// How long a take that is one pass of a loop is played on end, in seconds.
    double m_loopSeconds = 6.0;
    /// The largest part of a segment's feet that may point backwards (`backwardFeet`).
    double m_backwardFeet = 0.1;
};

/// A part of a take that gave no segment.
struct LostTime {
    /// Why, in a few words that are the same for every take, such as `calibration pose`.
    std::string m_reason;
    double m_seconds = 0.0;
};

/// What preparing one take gave.
struct PreparedTake {
    /// The segments, each followed by its mirror image (named `<segment>_mirror`), at the dataset's frame rate.
    std::vector<MotionClip> m_segments;
    /// Why the whole take was dropped, when it was.
    std::optional<std::string> m_dropped;
    /// How far the take, or the last of its stretches, was moved up to stand on the ground, in metres.
    double m_lift = 0.0;
    /// How long the take is, a loop as one pass, and what of it was lost, in seconds. The rest is in the segments.
    double m_readSeconds = 0.0;
    std::vector<LostTime> m_lost;
};

/// Turns one take of `source` into dataset segments on `canonical`. Retargets it and plays a loop on end, then keeps
/// the stretches the source names for it or, without any, what lies between the calibration poses at its start and end,
/// if the source has them. Moments in which a joint moves faster than a body can (a marker glitch) are left out, and
/// the stretch parts there. Each part has its joints brought inside `limits`, is stood on the ground, has its foot
/// contacts labelled at the take's own frame rate, is resampled to `DATASET_FRAME_SECONDS` and is cut into segments at
/// its quietest moments. Every segment comes with its mirror image, unless the feet of either point backwards
/// (`backwardFeet`). Segments are named
/// `<take>_<index>`, from 0. A take of which nothing is left, or that is too short for a segment, gives none. Fails
/// when the take cannot be retargeted, does not loop as the source says, or ends before a stretch the source names.
[[nodiscard]] Common::ToolResult<PreparedTake> prepareTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    const ClipLimits& limits,
    std::string_view takeName,
    const PreparationOptions& options = {});

}  // namespace MakersDozen::Tools::Motion
