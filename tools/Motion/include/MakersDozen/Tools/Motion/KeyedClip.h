#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// The `formatVersion` of keyed clip files this build reads.
inline constexpr std::uint32_t KEYED_CLIP_FORMAT_VERSION = 1;

/// The file name ending of a keyed clip, which a character spec's `clips` may name beside `.clip.json` files.
inline constexpr std::string_view KEYED_CLIP_EXTENSION = ".keys.json";

/// An axis of glTF's frame: X to the body's left, Y up, Z forward.
enum class TurnAxis : std::uint8_t {
    X,
    Y,
    Z,
};

/// A turn of a bone around one axis, in degrees; positive turns counterclockwise looking down the axis towards the
/// origin (the right-hand rule).
struct BoneTurn {
    TurnAxis m_axis = TurnAxis::X;
    double m_degrees = 0.0;
};

/// The pose at one moment of a keyed clip.
struct ClipKey {
    /// Seconds from the clip's start.
    double m_time = 0.0;
    /// How far the root sits from its rest place, in metres.
    Common::Vec3d m_root{};
    /// Each named bone's turns, applied in order. A bone turns around the axes as they point at rest, carried along by
    /// the turns of the bones above it, so a forearm bent around X stays bent as the upper arm swings. Bones a key does
    /// not name keep their rest pose.
    std::map<std::string, std::vector<BoneTurn>> m_bones;
};

/// A clip written by hand as a few poses, which `sampleKeyedClip` eases between.
struct KeyedClip {
    std::string m_name;
    double m_frameSeconds = DATASET_FRAME_SECONDS;
    ClipProvenance m_provenance;
    /// At least two keys, in increasing time, the first at 0.
    std::vector<ClipKey> m_keys;
};

/// Parses the JSON text of a keyed clip: `formatVersion` 1, a `name`, an optional positive `frameSeconds`, a
/// `provenance` with `source`, `take`, `licence` and `attribution`, and `keys`, each with a `time`, an optional `root`
/// of three numbers and an optional `bones` object mapping a bone name to a list of `[axis, degrees]` pairs, the axis
/// `"x"`, `"y"` or `"z"`. Fails with `INVALID_DATA` naming what is wrong.
[[nodiscard]] Common::ToolResult<KeyedClip> parseKeyedClipJson(std::string_view text);

/// `clip` as a motion clip on `skeleton` (the canonical skeleton, as `canonicalSkeleton` gives it), sampled every
/// `m_frameSeconds` from the first key to the last: between two keys each bone's turn eases in and out (a smoothstep
/// of the time between them) along the shorter arc, and the root's offset with it. Foot contacts are found as for a
/// prepared take (`findFootContacts`). Fails with `INVALID_ARGUMENT` when a key names a bone the skeleton lacks, and
/// as `findFootContacts` does.
[[nodiscard]] Common::ToolResult<MotionClip> sampleKeyedClip(const KeyedClip& clip, const ClipSkeleton& skeleton);

/// The motion clip in the file at `path`: a clip as `parseClipJson` reads it, or for a name that ends in
/// `KEYED_CLIP_EXTENSION` a keyed clip, sampled on the canonical skeleton of `model`. Fails with the error of reading
/// or parsing it.
[[nodiscard]] Common::ToolResult<MotionClip> loadClip(
    const std::filesystem::path& path,
    const Character::AnnyModel& model);

}  // namespace MakersDozen::Tools::Motion
