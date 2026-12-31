#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Motion {

/// The `formatVersion` of motion source files this build reads.
inline constexpr std::uint32_t MOTION_SOURCE_FORMAT_VERSION = 2;

/// How a source stores its takes.
enum class TakeFormat : std::uint8_t {
    /// One `.bvh` file per take.
    BVH,
    /// One `.asf` skeleton per subject and one `.amc` file per take, as the CMU database stores them.
    ASF_AMC,
    /// One `.fbx` file per take.
    FBX,
};

/// What the terms of a source's data allow a model that learned from it.
enum class SourceTerms : std::uint8_t {
    /// It may be released.
    RELEASE,
    /// It may be trained and tried, but not released: the source's terms are still to be confirmed.
    PENDING,
    /// Clips from the source are for demonstrations only, and no model of the project may learn from them.
    DEMO,
};

/// A stretch of a take, from its frame `m_first` up to and including `m_last`, counted from 0 at the take's own rate.
struct FrameRange {
    std::size_t m_first = 0;
    std::size_t m_last = 0;
};

/// A remark on all takes whose names match `m_takes`, in which `*` stands for any run of characters.
struct TakeNote {
    std::string m_takes;
    std::string m_text;
};

/// How a bone's rest pose is lined up with that of the source joint that drives it.
enum class RestMatch : std::uint8_t {
    /// The bone points the way the source's does, for limbs. One that ends a limb, such as a hand, goes on from it as
    /// at
    /// rest.
    AIM,
    /// The bone points the way the source's does seen from above and keeps its own slope, for feet, which stand flat at
    /// rest in both skeletons however high their ankles are.
    LEVEL,
    /// Both hold the same posture at rest, so the bone only takes the source's turns, for bones such as the collar
    /// bones that run between different points in different skeletons.
    SAME,
};

/// One bone of the canonical skeleton and the source joint that drives it.
struct BoneMapEntry {
    /// The canonical (Anny) bone.
    std::string m_target;
    /// The source joint whose rotation the bone takes.
    std::string m_source;
    /// The canonical bone the bone points at, to line the two skeletons' rest poses up; by default its first
    /// descendant in the map. A bone with no aim takes the source rotation as it is.
    std::optional<std::string> m_aim;
    RestMatch m_rest = RestMatch::AIM;
};

/// A motion capture source: where its takes come from, the terms they are under, how to read them and its bone map,
/// written by hand once per source in a `.source.json` file.
struct MotionSource {
    /// A short identifier, such as `cmu`, used in segment names and the manifest.
    std::string m_id;
    std::string m_name;
    /// The licence of the source's data, such as `CC-BY-4.0`, and the attribution it asks for.
    std::string m_licence;
    std::string m_attribution;
    std::string m_url;
    TakeFormat m_format = TakeFormat::BVH;
    /// The time between frames, for formats that do not store it.
    std::optional<double> m_frameSeconds;
    /// Metres per unit of the source's lengths.
    double m_metresPerUnit = 1.0;
    /// The rotation from the source's axes to glTF's (Y up, +Z forward), from its `up` and `forward` axes.
    Common::Mat3d m_toGltf{};
    std::vector<BoneMapEntry> m_bones;
    SourceTerms m_terms = SourceTerms::PENDING;
    /// The stretches of a take to keep, by the take's name. A take listed here is cut to them and not searched for its
    /// calibration pose.
    std::map<std::string, std::vector<FrameRange>, std::less<>> m_cuts;
    /// The takes to leave out, each with the reason.
    std::vector<TakeNote> m_excluded;
    /// What is done in the takes, such as `walk`, for the account of hours; the first match counts.
    std::vector<TakeNote> m_actions;
    /// The takes, as `TakeNote::m_takes` names them, that are one pass of a loop, ending in the pose they start in.
    std::vector<std::string> m_loops;
    /// Whether takes start and end in a calibration pose near their skeleton's rest pose, which has to be cut.
    bool m_calibrated = true;
    /// The name of the take, beside the others, that gives every take's skeleton its rest pose, for files that store
    /// none of their own.
    std::optional<std::string> m_restTake;
    /// How many of the folders a take lies in belong to its name, for sources that use the same file names in each.
    std::uint32_t m_nameFolders = 0;
    /// The text after which a take's name no longer names its performer. When it is given, all takes of a performer go
    /// into the same set.
    std::optional<std::string> m_performerEnds;
    /// The text after which a take's name no longer names the style it is performed in, for sources of styles.
    std::optional<std::string> m_styleEnds;
};

/// The name of `terms` as source files and manifests write it: `release`, `pending` or `demo`.
[[nodiscard]] std::string_view sourceTermsName(SourceTerms terms) noexcept;

/// The terms named `name`.
[[nodiscard]] std::optional<SourceTerms> parseSourceTerms(std::string_view name) noexcept;

/// The name of the take in the file `path`: its name without extension, after those of the folders the source counts
/// in, joined by `_`.
[[nodiscard]] std::string takeName(const MotionSource& source, const std::filesystem::path& path);

/// Why `source` leaves out the take `take`, or none when it does not.
[[nodiscard]] std::optional<std::string> exclusionReason(const MotionSource& source, std::string_view take);

/// Whether the take `take` is one pass of a loop.
[[nodiscard]] bool isLoop(const MotionSource& source, std::string_view take);

/// What is done in the take `take`, or `unnamed` when the source does not say.
[[nodiscard]] std::string takeAction(const MotionSource& source, std::string_view take);

/// Who performed the take `take`, for sources whose takes are kept together by performer.
[[nodiscard]] std::optional<std::string> takePerformer(const MotionSource& source, std::string_view take);

/// The style the take `take` is performed in, for sources whose takes are named after their style.
[[nodiscard]] std::optional<std::string> takeStyle(const MotionSource& source, std::string_view take);

/// The source's axis written as `+x`, `-y` and so on, as a unit vector, or `std::nullopt`.
[[nodiscard]] std::optional<Common::Vec3d> parseSignedAxis(std::string_view text) noexcept;

/// Parses the JSON text of a motion source. Requires `formatVersion`, `id`, `licence`, `terms`, `format`,
/// `metresPerUnit`, `up`, `forward` and `bones`, and `frameSeconds` for ASF/AMC; refuses unknown fields. A bone map
/// entry is either the source joint's name or an object with `source` and `aim`. `cuts` maps a take's name to its
/// stretches, each `[first, last]`; `exclude` lists objects with `takes` and `reason`, and `actions` objects with
/// `takes` and `action`. Fails with `INVALID_ARGUMENT` naming the first field that is wrong.
[[nodiscard]] Common::ToolResult<MotionSource> parseMotionSource(std::string_view text);

}  // namespace MakersDozen::Tools::Motion
