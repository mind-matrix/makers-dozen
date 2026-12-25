#include "MakersDozen/Tools/Motion/TakePreparation.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "MakersDozen/Tools/Motion/Retarget.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Stretch = std::pair<std::size_t, std::size_t>;

constexpr char CALIBRATION[] = "calibration pose";
constexpr char OUTSIDE_CUTS[] = "outside the cuts";
constexpr char GLITCH[] = "glitch";
constexpr char TOO_SHORT[] = "too short";
constexpr char BACKWARD_FEET[] = "feet point backwards";

/// The least time worth an entry in the account, in seconds: rounding to whole frames gives less.
constexpr double LEAST_LOSS = 1e-6;

void lose(PreparedTake& prepared, std::string reason, double seconds) {
    if (seconds > LEAST_LOSS) {
        prepared.m_lost.push_back(LostTime{std::move(reason), seconds});
    }
}

/// The frames `[first, last)` of `clip` to keep: the stretches `source` names, or what is between the calibration
/// poses.
ToolResult<std::vector<Stretch>> keptStretches(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    const MotionClip& clip,
    const TrimOptions& options) {
    using Result = ToolResult<std::vector<Stretch>>;
    if (const auto cuts = source.m_cuts.find(clip.m_name); cuts != source.m_cuts.end()) {
        std::vector<Stretch> stretches;
        for (const FrameRange& cut : cuts->second) {
            if (cut.m_last >= frameCount(clip)) {
                return Common::toolFailure<std::vector<Stretch>>(
                    ToolErrorCode::INVALID_ARGUMENT,
                    "cuts." + clip.m_name + ": frame " + std::to_string(cut.m_last) + " is beyond the take's " +
                        std::to_string(frameCount(clip)) + " frames");
            }
            stretches.emplace_back(cut.m_first, cut.m_last + 1);
        }
        return Result::success(std::move(stretches));
    }
    if (!source.m_calibrated) {
        return Result::success({Stretch{0, frameCount(clip)}});
    }
    ToolResult<MotionClip> calibration = retargetTake(restPoseTake(take), source, canonical, clip.m_name);
    if (!calibration) {
        return Result::failure(calibration.error());
    }
    const Stretch kept = trimmedRange(clip, frameRotations(calibration.value(), 0), options);
    return Result::success(kept.first < kept.second ? std::vector<Stretch>{kept} : std::vector<Stretch>{});
}

/// The parts of `stretch` of `clip` that lie further than `margin` seconds from each of its `glitches`.
std::vector<Stretch> partsWithoutGlitches(
    const MotionClip& clip,
    const Stretch& stretch,
    const std::vector<Glitch>& glitches,
    double margin) {
    const auto around = static_cast<std::size_t>(std::ceil(margin / clip.m_frameSeconds));
    std::vector<Stretch> parts;
    std::size_t first = stretch.first;
    for (const Glitch& glitch : glitches) {
        const std::size_t frame = stretch.first + glitch.m_frame;
        if (frame > first + around) {
            parts.emplace_back(first, frame - around);
        }
        first = std::max(first, frame + around);
    }
    if (first < stretch.second) {
        parts.emplace_back(first, stretch.second);
    }
    return parts;
}

/// Adds the segments of `stretch`, one stretch of the take `takeName`, and their mirror images to `prepared`.
ToolResult<void> addSegments(
    MotionClip stretch,
    const ClipLimits& limits,
    std::string_view takeName,
    const PreparationOptions& options,
    PreparedTake& prepared) {
    const ToolResult<double> lift = levelGround(stretch);
    if (!lift) {
        return ToolResult<void>::failure(lift.error());
    }
    const MotionClip recorded = resampleClip(stretch, DATASET_FRAME_SECONDS);
    limitJoints(stretch, limits);
    const ToolResult<double> liftAfterLimits = levelGround(stretch);
    if (!liftAfterLimits) {
        return ToolResult<void>::failure(liftAfterLimits.error());
    }
    prepared.m_lift = lift.value() + liftAfterLimits.value();
    if (ToolResult<void> contacts = findFootContacts(stretch, options.m_contacts); !contacts) {
        return contacts;
    }
    const MotionClip clip = resampleClip(stretch, DATASET_FRAME_SECONDS);
    const double whole = static_cast<double>(frameCount(stretch)) * stretch.m_frameSeconds;
    double rest = whole;
    for (const auto& [first, last] : segmentClip(clip, options.m_segments)) {
        const double seconds = whole * static_cast<double>(last - first) / static_cast<double>(frameCount(clip));
        rest -= seconds;
        const MotionClip asRecorded = sliceClip(recorded, first, last);
        if (std::max(backwardFeet(asRecorded), backwardFeet(mirrorClip(asRecorded))) > options.m_backwardFeet) {
            lose(prepared, BACKWARD_FEET, seconds);
            continue;
        }
        MotionClip segment = sliceClip(clip, first, last);
        MotionClip mirror = mirrorClip(segment);
        segment.m_name = std::string(takeName) + "_" + std::to_string(prepared.m_segments.size() / 2);
        mirror.m_name = segment.m_name + "_mirror";
        prepared.m_segments.push_back(std::move(segment));
        prepared.m_segments.push_back(std::move(mirror));
    }
    lose(prepared, TOO_SHORT, rest);
    return ToolResult<void>::success();
}

}  // namespace

ToolResult<PreparedTake> prepareTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    const ClipLimits& limits,
    std::string_view takeName,
    const PreparationOptions& options) {
    using Result = ToolResult<PreparedTake>;
    ToolResult<MotionClip> retargeted = retargetTake(take, source, canonical, takeName);
    if (!retargeted) {
        return Result::failure(retargeted.error());
    }
    const auto recorded = static_cast<double>(frameCount(retargeted.value()));
    if (isLoop(source, takeName)) {
        retargeted = repeatLoop(retargeted.value(), options.m_loopSeconds);
        if (!retargeted) {
            return Result::failure(retargeted.error());
        }
    }
    const MotionClip& clip = retargeted.value();
    ToolResult<std::vector<Stretch>> stretches = keptStretches(take, source, canonical, clip, options.m_trim);
    if (!stretches) {
        return Result::failure(stretches.error());
    }
    PreparedTake prepared;
    prepared.m_readSeconds = static_cast<double>(frameCount(clip)) * clip.m_frameSeconds;
    double outside = prepared.m_readSeconds;
    std::optional<std::string> dropped;
    if (stretches.value().empty()) {
        dropped = "nothing is left once the calibration pose is cut";
    }
    for (const Stretch& stretch : stretches.value()) {
        double glitched = static_cast<double>(stretch.second - stretch.first) * clip.m_frameSeconds;
        outside -= glitched;
        const std::vector<Glitch> glitches =
            findGlitches(sliceClip(clip, stretch.first, stretch.second), options.m_glitch);
        if (!glitches.empty()) {
            dropped =
                glitches.front().m_problem + " at frame " + std::to_string(stretch.first + glitches.front().m_frame);
        }
        for (const auto& [first, last] : partsWithoutGlitches(clip, stretch, glitches, options.m_glitchMargin)) {
            glitched -= static_cast<double>(last - first) * clip.m_frameSeconds;
            ToolResult<void> added = addSegments(sliceClip(clip, first, last), limits, takeName, options, prepared);
            if (!added) {
                return Result::failure(added.error());
            }
        }
        lose(prepared, GLITCH, glitched);
    }
    lose(prepared, source.m_cuts.contains(takeName) ? OUTSIDE_CUTS : CALIBRATION, outside);
    if (prepared.m_segments.empty()) {
        prepared.m_dropped = std::move(dropped);
    }
    const double onePass = recorded / static_cast<double>(frameCount(clip));
    prepared.m_readSeconds *= onePass;
    for (LostTime& lost : prepared.m_lost) {
        lost.m_seconds *= onePass;
    }
    return Result::success(std::move(prepared));
}

}  // namespace MakersDozen::Tools::Motion
