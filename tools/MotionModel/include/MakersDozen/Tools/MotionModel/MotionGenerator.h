#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/ClipLimits.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionRequest.h"
#include "MakersDozen/Tools/Motion/TakeRepair.h"
#include "MakersDozen/Tools/MotionModel/ModelInfo.h"
#include "MakersDozen/Tools/MotionModel/Networks.h"

namespace MakersDozen::Tools::MotionModel {

/// One clip made from a request.
struct GeneratedTake {
    Motion::MotionClip m_clip;
    std::uint64_t m_seed = 0;
    Motion::TakeRepair m_repair;
    /// What the prompt says that the clip does not do (`Motion::captionDisagreements`).
    std::vector<std::string> m_disagreements;
    /// How fast the feet slide while they touch the ground, in metres per second, before a fit holds them still.
    double m_footSkate = 0.0;
    /// How well the clip matches the prompt, from -1 to 1; absent when the model cannot tell.
    std::optional<double> m_match;
    /// `Motion::seamJolt` of a loop.
    std::optional<double> m_seamJolt;
};

/// A take that could not be made.
struct DroppedTake {
    std::uint64_t m_seed = 0;
    std::string m_reason;
};

/// A caption the model learned from and how near it is to a prompt: 1 for the same.
struct NearCaption {
    LearnedCaption m_caption;
    double m_likeness = 0.0;
};

/// What came of a request.
struct GeneratedClips {
    /// Best first: those that do what the prompt says, then those whose feet slide least, then those that match the
    /// prompt best.
    std::vector<GeneratedTake> m_takes;
    std::vector<DroppedTake> m_dropped;
    /// The length asked for, or the one that such clips usually have, in seconds.
    double m_seconds = 0.0;
    /// The end of a prompt that was too long to be read whole.
    std::string m_unread;
    /// The captions nearest to the prompt, and whether even the nearest is so far that the model has not learned
    /// anything like it. Empty when the model has none.
    std::vector<NearCaption> m_nearest;
    bool m_isFarFromLearned = false;
    double m_textSeconds = 0.0;
    double m_networkSeconds = 0.0;
    double m_repairSeconds = 0.0;
    /// The most memory the program has held at once, in bytes; absent where the system does not say.
    std::optional<std::uint64_t> m_peakMemory;
};

/// The likeness to the nearest caption below which a prompt counts as unlike anything learned. A starting value.
inline constexpr double FAR_FROM_LEARNED = 0.5;

/// Makes clips from requests.
class MotionGenerator final {
public:
    /// Makes clips on `skeleton` whose joints stay inside `limits` (`Motion::canonicalLimits`). The networks have to
    /// outlive the generator. Fails with `UNSUPPORTED` when the model behind `info` moves other bones.
    [[nodiscard]] static Common::ToolResult<MotionGenerator> create(
        TextEncoderInterface& encoder,
        MotionNetworkInterface& network,
        ModelInfo info,
        const Motion::ClipSkeleton& skeleton,
        Motion::ClipLimits limits);

    /// The clips `request` asks for, whose own clips are read from `directory`. A take that fails is dropped, and the
    /// others go on; the call fails with the reason of the first when none is left. Fails with `INVALID_DATA` naming
    /// the field when the request is wrong, asks for a style the model does not know, or names a clip on other bones,
    /// and with `INVALID_ARGUMENT` when the prompt holds no word.
    [[nodiscard]] Common::ToolResult<GeneratedClips> generate(
        const Motion::MotionRequest& request,
        const std::filesystem::path& directory);

private:
    MotionGenerator(
        TextEncoderInterface& encoder,
        MotionNetworkInterface& network,
        ModelInfo info,
        Motion::ClipLimits limits);

    TextEncoderInterface* m_encoder;
    MotionNetworkInterface* m_network;
    ModelInfo m_info;
    Motion::ClipLimits m_limits;
};

}  // namespace MakersDozen::Tools::MotionModel
