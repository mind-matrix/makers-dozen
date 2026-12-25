#include "MakersDozen/Tools/Motion/TakePreparation.h"

#include <string>
#include <utility>

#include "MakersDozen/Tools/Motion/Retarget.h"

namespace MakersDozen::Tools::Motion {

Common::ToolResult<PreparedTake> prepareTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    std::string_view takeName,
    const PreparationOptions& options) {
    using Result = Common::ToolResult<PreparedTake>;
    Common::ToolResult<MotionClip> retargeted = retargetTake(take, source, canonical, takeName);
    if (!retargeted) {
        return Result::failure(retargeted.error());
    }
    Common::ToolResult<MotionClip> calibration = retargetTake(restPoseTake(take), source, canonical, takeName);
    if (!calibration) {
        return Result::failure(calibration.error());
    }
    PreparedTake prepared;
    const auto [first, last] = trimmedRange(retargeted.value(), frameRotations(calibration.value(), 0), options.m_trim);
    if (first >= last) {
        prepared.m_dropped = "nothing is left once the calibration pose is cut";
        return Result::success(std::move(prepared));
    }
    MotionClip trimmed = sliceClip(retargeted.value(), first, last);
    if (std::optional<std::string> glitch = findGlitch(trimmed, options.m_glitch)) {
        prepared.m_dropped = std::move(glitch);
        return Result::success(std::move(prepared));
    }
    Common::ToolResult<double> lift = levelGround(trimmed);
    if (!lift) {
        return Result::failure(lift.error());
    }
    prepared.m_lift = lift.value();
    if (Common::ToolResult<void> contacts = findFootContacts(trimmed, options.m_contacts); !contacts) {
        return Result::failure(contacts.error());
    }
    const MotionClip clip = resampleClip(trimmed, DATASET_FRAME_SECONDS);
    const auto ranges = segmentClip(clip, options.m_segments);
    for (std::size_t index = 0; index < ranges.size(); ++index) {
        MotionClip segment = sliceClip(clip, ranges[index].first, ranges[index].second);
        segment.m_name = std::string(takeName) + "_" + std::to_string(index);
        MotionClip mirror = mirrorClip(segment);
        mirror.m_name = segment.m_name + "_mirror";
        prepared.m_segments.push_back(std::move(segment));
        prepared.m_segments.push_back(std::move(mirror));
    }
    return Result::success(std::move(prepared));
}

}  // namespace MakersDozen::Tools::Motion
