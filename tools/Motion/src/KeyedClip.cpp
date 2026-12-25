#include "MakersDozen/Tools/Motion/KeyedClip.h"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>
#include <optional>
#include <utility>

#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Quatd;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Json = nlohmann::json;

constexpr std::size_t MIN_KEYS = 2;
constexpr double MAX_CLIP_SECONDS = 60.0;
constexpr double TIME_EPSILON = 1e-9;

template <typename T>
ToolResult<T> invalidKeys(std::string_view reason) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, "keyed clip: " + std::string(reason));
}

[[nodiscard]] std::string readString(const Json& object, std::string_view field) {
    const auto found = object.find(field);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

[[nodiscard]] std::optional<Vec3d> readVector(const Json& value) {
    if (!value.is_array() || value.size() != 3 ||
        !std::ranges::all_of(value, [](const Json& number) { return number.is_number(); })) {
        return std::nullopt;
    }
    return Vec3d{value[0].get<double>(), value[1].get<double>(), value[2].get<double>()};
}

[[nodiscard]] std::optional<TurnAxis> readAxis(const Json& value) {
    if (!value.is_string()) {
        return std::nullopt;
    }
    const std::string axis = value.get<std::string>();
    if (axis == "x") {
        return TurnAxis::X;
    }
    if (axis == "y") {
        return TurnAxis::Y;
    }
    if (axis == "z") {
        return TurnAxis::Z;
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<std::vector<BoneTurn>> readTurns(const Json& value) {
    if (!value.is_array() || value.empty()) {
        return std::nullopt;
    }
    std::vector<BoneTurn> turns;
    for (const Json& turn : value) {
        if (!turn.is_array() || turn.size() != 2 || !turn[1].is_number()) {
            return std::nullopt;
        }
        const std::optional<TurnAxis> axis = readAxis(turn[0]);
        const double degrees = turn[1].get<double>();
        if (!axis || !std::isfinite(degrees)) {
            return std::nullopt;
        }
        turns.push_back(BoneTurn{.m_axis = *axis, .m_degrees = degrees});
    }
    return turns;
}

[[nodiscard]] ToolResult<ClipKey> readKey(const Json& value, std::size_t index) {
    const std::string name = "key " + std::to_string(index);
    if (!value.is_object()) {
        return invalidKeys<ClipKey>(name + " is not an object");
    }
    ClipKey key;
    const auto time = value.find("time");
    if (time == value.end() || !time->is_number() || !std::isfinite(time->get<double>())) {
        return invalidKeys<ClipKey>(name + " needs a time in seconds");
    }
    key.m_time = time->get<double>();
    if (const auto root = value.find("root"); root != value.end()) {
        const std::optional<Vec3d> offset = readVector(*root);
        if (!offset || !std::isfinite(offset->x) || !std::isfinite(offset->y) || !std::isfinite(offset->z)) {
            return invalidKeys<ClipKey>(name + " has a root that is not three numbers");
        }
        key.m_root = *offset;
    }
    if (const auto bones = value.find("bones"); bones != value.end()) {
        if (!bones->is_object()) {
            return invalidKeys<ClipKey>(name + " has bones that are not an object");
        }
        for (const auto& [bone, turns] : bones->items()) {
            std::optional<std::vector<BoneTurn>> read = readTurns(turns);
            if (!read) {
                return invalidKeys<ClipKey>(
                    name + " turns " + bone + " with something other than a list of [axis, degrees] pairs");
            }
            key.m_bones.emplace(bone, std::move(*read));
        }
    }
    return ToolResult<ClipKey>::success(std::move(key));
}

[[nodiscard]] Quatd turnQuaternion(const BoneTurn& turn) {
    const double half = turn.m_degrees * std::numbers::pi / 360.0;
    const double s = std::sin(half);
    switch (turn.m_axis) {
        case TurnAxis::X:
            return {s, 0.0, 0.0, std::cos(half)};
        case TurnAxis::Y:
            return {0.0, s, 0.0, std::cos(half)};
        case TurnAxis::Z:
            return {0.0, 0.0, s, std::cos(half)};
    }
    return {};
}

[[nodiscard]] Mat3d keyTurn(const ClipKey& key, const std::string& bone) {
    Quatd turn{};
    if (const auto found = key.m_bones.find(bone); found != key.m_bones.end()) {
        for (const BoneTurn& part : found->second) {
            turn = turnQuaternion(part) * turn;
        }
    }
    return Common::toMat3(Common::normalize(turn));
}

[[nodiscard]] double smoothstep(double t) {
    return t * t * (3.0 - 2.0 * t);
}

}  // namespace

ToolResult<KeyedClip> parseKeyedClipJson(std::string_view text) {
    const Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return invalidKeys<KeyedClip>("the text is not a JSON object");
    }
    const auto version = document.find("formatVersion");
    if (version == document.end() || !version->is_number_unsigned() ||
        version->get<std::uint32_t>() != KEYED_CLIP_FORMAT_VERSION) {
        return invalidKeys<KeyedClip>("formatVersion must be 1");
    }
    KeyedClip clip;
    clip.m_name = readString(document, "name");
    if (clip.m_name.empty()) {
        return invalidKeys<KeyedClip>("name must be a non-empty string");
    }
    if (const auto frameSeconds = document.find("frameSeconds"); frameSeconds != document.end()) {
        if (!frameSeconds->is_number() || !(frameSeconds->get<double>() > 0.0)) {
            return invalidKeys<KeyedClip>("frameSeconds must be a positive number");
        }
        clip.m_frameSeconds = frameSeconds->get<double>();
    }
    const auto provenance = document.find("provenance");
    if (provenance == document.end() || !provenance->is_object() || readString(*provenance, "source").empty() ||
        readString(*provenance, "licence").empty()) {
        return invalidKeys<KeyedClip>("provenance must name at least a source and a licence");
    }
    clip.m_provenance = ClipProvenance{
        readString(*provenance, "source"),
        readString(*provenance, "take"),
        readString(*provenance, "licence"),
        readString(*provenance, "attribution")};
    const auto keys = document.find("keys");
    if (keys == document.end() || !keys->is_array() || keys->size() < MIN_KEYS) {
        return invalidKeys<KeyedClip>("keys must be an array of at least two keys");
    }
    for (std::size_t index = 0; index < keys->size(); ++index) {
        ToolResult<ClipKey> key = readKey((*keys)[index], index);
        if (!key) {
            return ToolResult<KeyedClip>::failure(key.error());
        }
        clip.m_keys.push_back(std::move(key.value()));
    }
    if (clip.m_keys.front().m_time != 0.0) {
        return invalidKeys<KeyedClip>("the first key must be at time 0");
    }
    for (std::size_t index = 1; index < clip.m_keys.size(); ++index) {
        if (clip.m_keys[index].m_time <= clip.m_keys[index - 1].m_time) {
            return invalidKeys<KeyedClip>("key " + std::to_string(index) + " is not later than the key before it");
        }
    }
    if (clip.m_keys.back().m_time > MAX_CLIP_SECONDS) {
        return invalidKeys<KeyedClip>("the last key must be at most 60 seconds in");
    }
    return ToolResult<KeyedClip>::success(std::move(clip));
}

ToolResult<MotionClip> sampleKeyedClip(const KeyedClip& clip, const ClipSkeleton& skeleton) {
    for (const ClipKey& key : clip.m_keys) {
        for (const auto& [bone, turns] : key.m_bones) {
            if (!findBone(skeleton, bone)) {
                return Common::toolFailure<MotionClip>(
                    ToolErrorCode::INVALID_ARGUMENT,
                    "keyed clip " + clip.m_name + " turns " + bone + ", which the clip skeleton lacks");
            }
        }
    }
    const std::size_t bones = skeleton.m_names.size();
    const std::vector<Common::RigidTransform> restWorld = clipRestWorldPose(skeleton);
    std::vector<std::vector<Mat3d>> keyTurns;
    for (const ClipKey& key : clip.m_keys) {
        std::vector<Mat3d> turns;
        for (std::size_t bone = 0; bone < bones; ++bone) {
            turns.push_back(keyTurn(key, skeleton.m_names[bone]));
        }
        keyTurns.push_back(std::move(turns));
    }

    MotionClip result;
    result.m_name = clip.m_name;
    result.m_frameSeconds = clip.m_frameSeconds;
    result.m_skeleton = skeleton;
    result.m_provenance = clip.m_provenance;
    const double length = clip.m_keys.back().m_time;
    const auto frames = static_cast<std::size_t>(std::llround(length / clip.m_frameSeconds)) + 1;
    std::size_t segment = 0;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const double time = std::min(static_cast<double>(frame) * clip.m_frameSeconds, length);
        while (segment + 2 < clip.m_keys.size() && time > clip.m_keys[segment + 1].m_time + TIME_EPSILON) {
            ++segment;
        }
        const ClipKey& from = clip.m_keys[segment];
        const ClipKey& to = clip.m_keys[segment + 1];
        const double share = smoothstep(std::clamp((time - from.m_time) / (to.m_time - from.m_time), 0.0, 1.0));
        result.m_rootPositions.push_back(restWorld[0].translation + from.m_root + share * (to.m_root - from.m_root));
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const Mat3d turn = slerp(keyTurns[segment][bone], keyTurns[segment + 1][bone], share);
            const Mat3d world = turn * restWorld[bone].rotation;
            const std::int32_t parent = skeleton.m_parents[bone];
            result.m_rotations.push_back(
                parent < 0 ? world : Common::transpose(restWorld[static_cast<std::size_t>(parent)].rotation) * world);
        }
    }
    if (ToolResult<void> contacts = findFootContacts(result); !contacts) {
        return ToolResult<MotionClip>::failure(contacts.error());
    }
    return ToolResult<MotionClip>::success(std::move(result));
}

ToolResult<MotionClip> loadClip(const std::filesystem::path& path, const Character::AnnyModel& model) {
    using Result = ToolResult<MotionClip>;
    const ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return Result::failure(text.error());
    }
    if (!path.string().ends_with(KEYED_CLIP_EXTENSION)) {
        return parseClipJson(text.value());
    }
    const ToolResult<KeyedClip> keyed = parseKeyedClipJson(text.value());
    if (!keyed) {
        return Result::failure(keyed.error());
    }
    const ToolResult<ClipSkeleton> canonical = canonicalSkeleton(model);
    if (!canonical) {
        return Result::failure(canonical.error());
    }
    return sampleKeyedClip(keyed.value(), canonical.value());
}

}  // namespace MakersDozen::Tools::Motion
