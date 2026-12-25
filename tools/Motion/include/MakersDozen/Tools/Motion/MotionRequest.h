#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/ClipTargets.h"

namespace MakersDozen::Tools::Motion {

/// The `formatVersion` of motion requests this build reads.
inline constexpr std::uint32_t MOTION_REQUEST_FORMAT_VERSION = 1;

/// What the names of a request file and of the clip made from it end in.
inline constexpr std::string_view MOTION_REQUEST_EXTENSION = ".motion.json";
inline constexpr std::string_view CLIP_EXTENSION = ".clip.json";

/// The fastest a path may lead a body across the ground, in metres per second.
inline constexpr double FASTEST_PATH = 8.0;

/// The shortest and longest clip that can be asked for, and the shortest loop, in seconds.
inline constexpr double SHORTEST_CLIP_SECONDS = 0.3;
inline constexpr double LONGEST_CLIP_SECONDS = 60.0;
inline constexpr double SHORTEST_LOOP_SECONDS = 0.7;

/// The longest stretch of a clip that can be made anew, in seconds.
inline constexpr double LONGEST_EDIT_SECONDS = 8.0;

/// A frame of another clip that the new clip has to hold.
struct RequestedPose {
    /// The clip's file, beside the request.
    std::string m_clip;
    /// The frame to take from it, at 30 frames a second; the last one when absent.
    std::optional<std::size_t> m_frame{};
    /// When to hold it, in seconds; at the end of the new clip when absent.
    std::optional<double> m_at{};
    /// Where to hold it, by X and Z in metres; left open when absent. A clip starts at 0, 0.
    std::optional<std::pair<double, double>> m_place{};
    /// Where the body looks then, in degrees to its left from +Z.
    double m_heading = 0.0;
};

/// A point on the ground to pass.
struct RequestedPoint {
    double m_at = 0.0;
    double m_x = 0.0;
    double m_z = 0.0;
    /// Where the body looks there, in degrees to its left from +Z.
    std::optional<double> m_heading{};
};

/// A place for a hand or a foot.
struct RequestedReach {
    Limb m_limb = Limb::RIGHT_HAND;
    double m_at = 0.0;
    Common::Vec3d m_place{};
};

/// A stretch of a clip to make anew, everything around it staying as it is.
struct RequestedEdit {
    /// The clip's file, beside the request.
    std::string m_clip;
    double m_from = 0.0;
    double m_to = 0.0;
};

/// What to make a clip from: words, and what else the clip has to do.
struct MotionRequest {
    std::string m_name;
    std::string m_prompt;
    /// How long the clip is; as long as clips of these words usually are when absent.
    std::optional<double> m_seconds{};
    /// The seed of the first take; the next ones take the numbers after it.
    std::uint64_t m_seed = 0;
    std::uint32_t m_takes = 1;
    bool m_loops = false;
    std::optional<std::string> m_style{};
    /// How far the clip is pushed towards its words and its targets; the model's own when absent.
    std::optional<double> m_textGuidance{};
    std::optional<double> m_targetGuidance{};
    std::vector<RequestedPose> m_poses{};
    std::vector<RequestedPoint> m_path{};
    std::vector<RequestedReach> m_reaches{};
    std::optional<RequestedEdit> m_edit{};
    /// The pose of the fingers (`handPoseNames`).
    std::optional<std::string> m_hands{};
    /// The model to use, as `motion-1.0`; the newest known when absent.
    std::optional<std::string> m_model{};
};

/// Parses the JSON text of a request and checks it as `checkMotionRequest` does. Fails with `INVALID_DATA` naming the
/// field that is wrong or unknown, as `path[1].at`.
[[nodiscard]] Common::ToolResult<MotionRequest> parseMotionRequest(std::string_view text);

/// Checks what can be known without a model: that there is a prompt, that numbers are in range, that every target is
/// inside the clip, that no two poses are at one frame, that no path is faster than `FASTEST_PATH`, and that a loop or
/// an edit asks for nothing it cannot be combined with. Fails with `INVALID_DATA` naming the field.
[[nodiscard]] Common::ToolResult<void> checkMotionRequest(const MotionRequest& request);

/// A number that tells requests apart: the SHA-256 of everything `request` says and of the clips it names, which are
/// read from `directory`. The order and spacing of its file do not count. Fails with `IO_FAILED` when a clip cannot be
/// read.
[[nodiscard]] Common::ToolResult<std::string> hashMotionRequest(
    const MotionRequest& request,
    const std::filesystem::path& directory);

/// Whether the clip beside the request at `path` (its name ending in `CLIP_EXTENSION` instead) was made from another
/// request than the file now holds; `false` when there is no such clip. Fails when the request, the clip or a clip the
/// request names cannot be read.
[[nodiscard]] Common::ToolResult<bool> isRequestChanged(const std::filesystem::path& path);

}  // namespace MakersDozen::Tools::Motion
