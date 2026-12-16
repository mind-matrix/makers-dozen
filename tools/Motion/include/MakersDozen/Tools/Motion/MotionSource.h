#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Motion {

/// The `formatVersion` of motion source files this build reads.
inline constexpr std::uint32_t MOTION_SOURCE_FORMAT_VERSION = 1;

/// How a source stores its takes.
enum class TakeFormat : std::uint8_t {
    /// One `.bvh` file per take.
    BVH,
    /// One `.asf` skeleton per subject and one `.amc` file per take, as the CMU database stores them.
    ASF_AMC,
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
};

/// The source's axis written as `+x`, `-y` and so on, as a unit vector, or `std::nullopt`.
[[nodiscard]] std::optional<Common::Vec3d> parseSignedAxis(std::string_view text) noexcept;

/// Parses the JSON text of a motion source. Requires `formatVersion`, `id`, `licence`, `format`, `metresPerUnit`, `up`,
/// `forward` and `bones`, and `frameSeconds` for ASF/AMC; refuses unknown fields. A bone map entry is either the source
/// joint's name or an object with `source` and `aim`. Fails with `INVALID_ARGUMENT` naming the first field that is
/// wrong.
[[nodiscard]] Common::ToolResult<MotionSource> parseMotionSource(std::string_view text);

}  // namespace MakersDozen::Tools::Motion
