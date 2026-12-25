#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/ClipLimits.h"
#include "MakersDozen/Tools/Motion/ClipTargets.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/TakeRepair.h"
#include "MakersDozen/Tools/MotionModel/ModelInfo.h"
#include "MakersDozen/Tools/MotionModel/Networks.h"
#include "MakersDozen/Tools/MotionModel/Sampling.h"

namespace MakersDozen::Tools::MotionModel {

/// The frames of a clip and what it has to do in them.
struct Scene {
    std::size_t m_frames = 0;
    Motion::ClipTargets m_targets;
};

/// A clip and what repairing it changed.
struct MadeClip {
    Motion::MotionClip m_clip;
    Motion::TakeRepair m_repair;
};

/// Makes the clips of one take, each from other noise of the take's seed.
class TakeMaker final {
public:
    struct Prompt {
        const EncodedText* m_words = nullptr;
        std::optional<std::size_t> m_style{};
    };

    TakeMaker(
        MotionNetworkInterface& network,
        const ModelInfo& info,
        const Motion::ClipLimits& limits,
        const Prompt& prompt,
        const SampleSettings& settings,
        std::uint64_t seed);

    /// A clip of `scene`. One too long for the network is made in windows that each start with the last second of the
    /// one before, and one too short for it is the start of a longer one.
    [[nodiscard]] Common::ToolResult<MadeClip> make(const Scene& scene);

    /// A clip of `frames` frames without targets, which starts at the origin, facing +Z. One too short for the network
    /// is the part of a longer one in which the body moves most.
    [[nodiscard]] Common::ToolResult<MadeClip> makeFree(std::size_t frames);

    /// A loop about `seconds` long whose seam the network has gone over. Fails with `UNSUPPORTED`, naming the nearest
    /// length that repeats, when nothing the network makes repeats.
    [[nodiscard]] Common::ToolResult<MadeClip> makeLoop(double seconds);

    /// How long the network and the repairs took, in seconds.
    [[nodiscard]] double networkSeconds() const noexcept;
    [[nodiscard]] double repairSeconds() const noexcept;

private:
    [[nodiscard]] Common::ToolResult<Motion::MotionClip> sample(const Scene& scene);
    [[nodiscard]] Common::ToolResult<Motion::MotionClip> sampleWindow(const Scene& window);
    [[nodiscard]] Common::ToolResult<MadeClip> findAndClose(double seconds);
    [[nodiscard]] Common::ToolResult<void> healSeam(MadeClip& loop);

    MotionNetworkInterface& m_network;
    const ModelInfo& m_info;
    const Motion::ClipLimits& m_limits;
    Prompt m_prompt;
    SampleSettings m_settings;
    std::uint64_t m_seed;
    std::uint64_t m_windows = 0;
    double m_networkSeconds = 0.0;
    double m_repairSeconds = 0.0;
};

/// The frame `frame` of `clip` as a pose to hold at `at`.
[[nodiscard]] Motion::PoseTarget poseOf(const Motion::MotionClip& clip, std::size_t frame, std::size_t at);

/// `clip` turned and moved so that at `frame` its root is above (`x`, `z`) and looks along `heading`.
[[nodiscard]] Motion::MotionClip
placedClip(const Motion::MotionClip& clip, std::size_t frame, double x, double z, double heading);

/// Puts the frame `source` of `from` in the place of the frame `target` of `to`, which moves the same bones.
void copyFrame(const Motion::MotionClip& from, std::size_t source, Motion::MotionClip& to, std::size_t target);

/// The frame nearest to `seconds`.
[[nodiscard]] std::size_t frameAt(double seconds);

/// The frames of a second, which clips and windows have in common where one goes on from the other.
inline constexpr std::size_t SECOND = 30;

}  // namespace MakersDozen::Tools::MotionModel
