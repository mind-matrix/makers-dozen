#include "MakersDozen/Tools/Motion/MotionClip.h"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Motion/HandPoses.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Quatd;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Json = nlohmann::json;

constexpr double PARALLEL_TOLERANCE = 1e-12;
/// The part of a frame by which two times count as the same.
constexpr double FRAME_TOLERANCE = 1e-9;

/// The reflection across the YZ plane, which swaps the body's left and right in glTF's frame.
constexpr Mat3d MIRROR{{{{-1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}}};

[[nodiscard]] Vec3d mirrored(const Vec3d& v) {
    return {-v.x, v.y, v.z};
}

/// The name of the bone on the other side of the body: `.L` and `.R` swap; other names stay.
[[nodiscard]] std::string partnerName(const std::string& name) {
    if (name.size() > 2 && name[name.size() - 2] == '.') {
        const char side = name.back();
        if (side == 'L' || side == 'R') {
            return name.substr(0, name.size() - 1) + (side == 'L' ? 'R' : 'L');
        }
    }
    return name;
}

template <typename T>
ToolResult<T> invalidClip(std::string_view reason) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, "clip: " + std::string(reason));
}

[[nodiscard]] Json quaternionJson(const Mat3d& rotation) {
    const Quatd q = Common::normalize(Common::toQuat(rotation));
    return Json::array({q.x, q.y, q.z, q.w});
}

[[nodiscard]] std::optional<Vec3d> readVector(const Json& value) {
    if (!value.is_array() || value.size() != 3 ||
        !std::ranges::all_of(value, [](const Json& number) { return number.is_number(); })) {
        return std::nullopt;
    }
    return Vec3d{value[0].get<double>(), value[1].get<double>(), value[2].get<double>()};
}

[[nodiscard]] std::optional<Mat3d> readQuaternion(const Json& value, std::size_t offset) {
    if (!value.is_array() || value.size() < offset + 4) {
        return std::nullopt;
    }
    std::array<double, 4> parts{};
    for (std::size_t index = 0; index < 4; ++index) {
        if (!value[offset + index].is_number()) {
            return std::nullopt;
        }
        parts[index] = value[offset + index].get<double>();
    }
    const Quatd q{parts[0], parts[1], parts[2], parts[3]};
    if (std::abs(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1.0) > 1e-6) {
        return std::nullopt;
    }
    return Common::toMat3(Common::normalize(q));
}

[[nodiscard]] std::string readString(const Json& object, std::string_view key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

/// The points that touch the ground in any frame of `clip` from `reach` before `position` up to `reach` after it (both
/// in frames of `clip`), or those of the frame `nearest` when there is none.
[[nodiscard]] std::array<bool, FOOT_POINT_COUNT>
contactsWithin(const MotionClip& clip, double position, double reach, std::size_t nearest) {
    const auto first = static_cast<std::size_t>(std::max(0.0, std::ceil(position - reach - FRAME_TOLERANCE)));
    const auto last = std::min(
        static_cast<std::size_t>(std::max(0.0, std::ceil(position + reach - FRAME_TOLERANCE))), clip.m_contacts.size());
    if (first >= last) {
        return clip.m_contacts[nearest];
    }
    std::array<bool, FOOT_POINT_COUNT> touching{};
    for (std::size_t frame = first; frame < last; ++frame) {
        for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
            touching[point] = touching[point] || clip.m_contacts[frame][point];
        }
    }
    return touching;
}

}  // namespace

ToolResult<std::vector<std::string>> clipBoneNames(const Character::AnnyModel& model) {
    auto reduction = Character::reduceRig(model.boneLabels(), model.boneParents(), Character::RigProfile::LIGHT);
    if (!reduction) {
        return Common::toolFailure<std::vector<std::string>>(reduction.error().m_code, reduction.error().m_message);
    }
    std::vector<std::size_t> bones(reduction.value().m_joints.begin(), reduction.value().m_joints.end());
    for (const std::string_view toe : CLIP_TOE_BONES) {
        const auto found = std::ranges::find(model.boneLabels(), toe);
        if (found == model.boneLabels().end()) {
            return Common::toolFailure<std::vector<std::string>>(
                ToolErrorCode::INVALID_ARGUMENT, "the model has no bone '" + std::string(toe) + "'");
        }
        bones.push_back(static_cast<std::size_t>(found - model.boneLabels().begin()));
    }
    std::ranges::sort(bones);
    std::vector<std::string> names;
    names.reserve(bones.size());
    for (const std::size_t bone : bones) {
        names.push_back(model.boneLabels()[bone]);
    }
    return ToolResult<std::vector<std::string>>::success(std::move(names));
}

ToolResult<ClipSkeleton> clipSkeleton(const Character::Skeleton& skeleton, std::span<const std::string> names) {
    std::vector<std::int32_t> clipIndexOfBone(skeleton.m_names.size(), -1);
    std::vector<std::size_t> bones;
    for (const std::string& name : names) {
        const auto found = std::ranges::find(skeleton.m_names, name);
        if (found == skeleton.m_names.end()) {
            return Common::toolFailure<ClipSkeleton>(
                ToolErrorCode::INVALID_ARGUMENT, "the skeleton has no bone '" + name + "'");
        }
        bones.push_back(static_cast<std::size_t>(found - skeleton.m_names.begin()));
    }
    std::ranges::sort(bones);
    ClipSkeleton clip;
    for (const std::size_t bone : bones) {
        clipIndexOfBone[bone] = static_cast<std::int32_t>(clip.m_names.size());
        std::int32_t parent = skeleton.m_parents[bone];
        while (parent >= 0 && clipIndexOfBone[static_cast<std::size_t>(parent)] < 0) {
            parent = skeleton.m_parents[static_cast<std::size_t>(parent)];
        }
        clip.m_names.push_back(skeleton.m_names[bone]);
        if (parent < 0) {
            if (!clip.m_parents.empty()) {
                return Common::toolFailure<ClipSkeleton>(
                    ToolErrorCode::INVALID_ARGUMENT, "the bones do not hang from one root");
            }
            clip.m_parents.push_back(-1);
            clip.m_rest.push_back(skeleton.m_restPoses[bone]);
        } else {
            clip.m_parents.push_back(clipIndexOfBone[static_cast<std::size_t>(parent)]);
            clip.m_rest.push_back(Common::compose(
                Common::inverse(skeleton.m_restPoses[static_cast<std::size_t>(parent)]), skeleton.m_restPoses[bone]));
        }
    }
    return ToolResult<ClipSkeleton>::success(std::move(clip));
}

ToolResult<Character::Skeleton> annySkeleton(const Character::AnnyModel& model, const Character::Phenotype& phenotype) {
    auto reduction = Character::reduceRig(model.boneLabels(), model.boneParents(), Character::RigProfile::LIGHT);
    if (!reduction) {
        return Common::toolFailure<Character::Skeleton>(reduction.error().m_code, reduction.error().m_message);
    }
    const Character::RestBody body = Character::toGltfFrame(Character::evaluateRestBody(model, phenotype));
    return ToolResult<Character::Skeleton>::success(Character::buildSkeleton(model, body, reduction.value()));
}

ToolResult<ClipSkeleton> canonicalSkeleton(const Character::AnnyModel& model) {
    auto skeleton = annySkeleton(model, Character::Phenotype{});
    if (!skeleton) {
        return Common::toolFailure<ClipSkeleton>(skeleton.error().m_code, skeleton.error().m_message);
    }
    auto names = clipBoneNames(model);
    if (!names) {
        return Common::toolFailure<ClipSkeleton>(names.error().m_code, names.error().m_message);
    }
    return clipSkeleton(skeleton.value(), names.value());
}

std::optional<std::size_t> findBone(const ClipSkeleton& skeleton, std::string_view name) {
    const auto found = std::ranges::find(skeleton.m_names, name);
    if (found == skeleton.m_names.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - skeleton.m_names.begin());
}

std::vector<RigidTransform>
clipWorldPose(const ClipSkeleton& skeleton, const Vec3d& rootPosition, std::span<const Mat3d> rotations) {
    std::vector<RigidTransform> world(skeleton.m_names.size());
    for (std::size_t bone = 0; bone < world.size(); ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        if (parent < 0) {
            world[bone] = RigidTransform{rotations[bone], rootPosition};
        } else {
            world[bone] = Common::compose(
                world[static_cast<std::size_t>(parent)],
                RigidTransform{rotations[bone], skeleton.m_rest[bone].translation});
        }
    }
    return world;
}

std::vector<RigidTransform> clipRestWorldPose(const ClipSkeleton& skeleton) {
    std::vector<Mat3d> rotations;
    rotations.reserve(skeleton.m_rest.size());
    for (const RigidTransform& rest : skeleton.m_rest) {
        rotations.push_back(rest.rotation);
    }
    return clipWorldPose(skeleton, skeleton.m_rest.empty() ? Vec3d{} : skeleton.m_rest[0].translation, rotations);
}

std::size_t frameCount(const MotionClip& clip) noexcept {
    return clip.m_rootPositions.size();
}

std::span<const Mat3d> frameRotations(const MotionClip& clip, std::size_t frame) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    return std::span<const Mat3d>(clip.m_rotations).subspan(frame * bones, bones);
}

std::vector<RigidTransform> clipWorldPose(const MotionClip& clip, std::size_t frame) {
    return clipWorldPose(clip.m_skeleton, clip.m_rootPositions[frame], frameRotations(clip, frame));
}

MotionClip sliceClip(const MotionClip& clip, std::size_t begin, std::size_t end) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    end = std::min(end, frameCount(clip));
    begin = std::min(begin, end);
    MotionClip slice = clip;
    slice.m_loops = clip.m_loops && begin == 0 && end == frameCount(clip);
    slice.m_rootPositions.assign(
        clip.m_rootPositions.begin() + static_cast<std::ptrdiff_t>(begin),
        clip.m_rootPositions.begin() + static_cast<std::ptrdiff_t>(end));
    slice.m_rotations.assign(
        clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(begin * bones),
        clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(end * bones));
    if (!clip.m_contacts.empty()) {
        slice.m_contacts.assign(
            clip.m_contacts.begin() + static_cast<std::ptrdiff_t>(begin),
            clip.m_contacts.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return slice;
}

MotionClip resampleClip(const MotionClip& clip, double frameSeconds) {
    MotionClip result = clip;
    result.m_frameSeconds = frameSeconds;
    result.m_rootPositions.clear();
    result.m_rotations.clear();
    result.m_contacts.clear();
    const std::size_t frames = frameCount(clip);
    if (frames == 0 || frameSeconds <= 0.0) {
        return result;
    }
    const std::size_t bones = clip.m_skeleton.m_names.size();
    const double lastTime = static_cast<double>(frames - 1) * clip.m_frameSeconds;
    const auto count = static_cast<std::size_t>(std::floor(lastTime / frameSeconds + FRAME_TOLERANCE)) + 1;
    for (std::size_t frame = 0; frame < count; ++frame) {
        const double position = static_cast<double>(frame) * frameSeconds / clip.m_frameSeconds;
        const std::size_t before = std::min(static_cast<std::size_t>(std::floor(position)), frames - 1);
        const std::size_t after = std::min(before + 1, frames - 1);
        const double t = std::clamp(position - static_cast<double>(before), 0.0, 1.0);
        result.m_rootPositions.push_back(
            clip.m_rootPositions[before] + (clip.m_rootPositions[after] - clip.m_rootPositions[before]) * t);
        for (std::size_t bone = 0; bone < bones; ++bone) {
            result.m_rotations.push_back(
                slerp(clip.m_rotations[before * bones + bone], clip.m_rotations[after * bones + bone], t));
        }
        if (!clip.m_contacts.empty()) {
            result.m_contacts.push_back(
                contactsWithin(clip, position, 0.5 * frameSeconds / clip.m_frameSeconds, t < 0.5 ? before : after));
        }
    }
    return result;
}

MotionClip mirrorClip(const MotionClip& clip) {
    const ClipSkeleton& skeleton = clip.m_skeleton;
    const std::size_t bones = skeleton.m_names.size();
    std::vector<std::size_t> partner(bones);
    for (std::size_t bone = 0; bone < bones; ++bone) {
        partner[bone] = findBone(skeleton, partnerName(skeleton.m_names[bone])).value_or(bone);
    }
    const std::vector<RigidTransform> rest = clipRestWorldPose(skeleton);
    MotionClip result = clip;
    result.m_mirrored = !clip.m_mirrored;
    std::vector<Mat3d> world(bones);
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        const std::vector<RigidTransform> pose = clipWorldPose(clip, frame);
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const std::size_t source = partner[bone];
            const Mat3d delta = pose[source].rotation * Common::transpose(rest[source].rotation);
            world[bone] = MIRROR * delta * MIRROR * rest[bone].rotation;
        }
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const std::int32_t parent = skeleton.m_parents[bone];
            result.m_rotations[frame * bones + bone] =
                parent < 0 ? world[bone] : Common::transpose(world[static_cast<std::size_t>(parent)]) * world[bone];
        }
        result.m_rootPositions[frame] = mirrored(clip.m_rootPositions[frame]);
        if (!clip.m_contacts.empty()) {
            const auto& contacts = clip.m_contacts[frame];
            result.m_contacts[frame] = {contacts[2], contacts[3], contacts[0], contacts[1]};
        }
    }
    return result;
}

std::string writeClipJson(const MotionClip& clip) {
    Json bones = Json::array();
    for (std::size_t bone = 0; bone < clip.m_skeleton.m_names.size(); ++bone) {
        const RigidTransform& rest = clip.m_skeleton.m_rest[bone];
        bones.push_back({
            {"name", clip.m_skeleton.m_names[bone]},
            {"parent", clip.m_skeleton.m_parents[bone]},
            {"restTranslation", Json::array({rest.translation.x, rest.translation.y, rest.translation.z})},
            {"restRotation", quaternionJson(rest.rotation)},
        });
    }
    Json positions = Json::array();
    Json rotations = Json::array();
    const std::size_t count = clip.m_skeleton.m_names.size();
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        const Vec3d& position = clip.m_rootPositions[frame];
        positions.push_back(Json::array({position.x, position.y, position.z}));
        Json frameRotation = Json::array();
        for (std::size_t bone = 0; bone < count; ++bone) {
            for (const Json& part : quaternionJson(clip.m_rotations[frame * count + bone])) {
                frameRotation.push_back(part);
            }
        }
        rotations.push_back(std::move(frameRotation));
    }
    Json contacts = Json::array();
    for (const auto& frame : clip.m_contacts) {
        contacts.push_back(Json::array({frame[0], frame[1], frame[2], frame[3]}));
    }
    Json provenance = {
        {"source", clip.m_provenance.m_source},
        {"take", clip.m_provenance.m_take},
        {"licence", clip.m_provenance.m_licence},
        {"attribution", clip.m_provenance.m_attribution}};
    if (!clip.m_provenance.m_terms.empty()) {
        provenance["terms"] = clip.m_provenance.m_terms;
    }
    Json document = {
        {"formatVersion", CLIP_FORMAT_VERSION},
        {"name", clip.m_name},
        {"frameSeconds", clip.m_frameSeconds},
        {"mirrored", clip.m_mirrored},
        {"provenance", std::move(provenance)},
        {"bones", std::move(bones)},
        {"rootPositions", std::move(positions)},
        {"rotations", std::move(rotations)},
        {"contacts", std::move(contacts)},
    };
    if (clip.m_loops) {
        document["loops"] = true;
    }
    if (!clip.m_hands.empty()) {
        document["hands"] = clip.m_hands;
    }
    return document.dump() + "\n";
}

ToolResult<MotionClip> parseClipJson(std::string_view text) {
    const Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return invalidClip<MotionClip>("the text is not a JSON object");
    }
    const auto version = document.find("formatVersion");
    if (version == document.end() || !version->is_number_unsigned() ||
        version->get<std::uint32_t>() != CLIP_FORMAT_VERSION) {
        return invalidClip<MotionClip>("formatVersion must be 1");
    }
    MotionClip clip;
    clip.m_name = readString(document, "name");
    const auto frameSeconds = document.find("frameSeconds");
    if (frameSeconds == document.end() || !frameSeconds->is_number() || frameSeconds->get<double>() <= 0.0) {
        return invalidClip<MotionClip>("frameSeconds must be a positive number");
    }
    clip.m_frameSeconds = frameSeconds->get<double>();
    if (const auto mirroredField = document.find("mirrored"); mirroredField != document.end()) {
        if (!mirroredField->is_boolean()) {
            return invalidClip<MotionClip>("mirrored must be true or false");
        }
        clip.m_mirrored = mirroredField->get<bool>();
    }
    if (const auto loops = document.find("loops"); loops != document.end()) {
        if (!loops->is_boolean()) {
            return invalidClip<MotionClip>("loops must be true or false");
        }
        clip.m_loops = loops->get<bool>();
    }
    clip.m_hands = readString(document, "hands");
    if (document.contains("hands") && !findHandPose(clip.m_hands)) {
        return invalidClip<MotionClip>("hands must be relaxed, open, loose fist or fist");
    }
    if (const auto provenance = document.find("provenance"); provenance != document.end() && provenance->is_object()) {
        clip.m_provenance = ClipProvenance{
            readString(*provenance, "source"),
            readString(*provenance, "take"),
            readString(*provenance, "licence"),
            readString(*provenance, "attribution"),
            readString(*provenance, "terms")};
        const std::string& terms = clip.m_provenance.m_terms;
        if (provenance->contains("terms") && terms != RELEASE_TERMS && terms != PENDING_TERMS && terms != DEMO_TERMS) {
            return invalidClip<MotionClip>("provenance.terms must be release, pending or demo");
        }
    }
    const auto bones = document.find("bones");
    if (bones == document.end() || !bones->is_array() || bones->empty()) {
        return invalidClip<MotionClip>("bones must be a non-empty array");
    }
    for (const Json& bone : *bones) {
        const auto parent = bone.find("parent");
        const auto translation = bone.find("restTranslation");
        const auto rotation = bone.find("restRotation");
        if (!bone.is_object() || readString(bone, "name").empty() || parent == bone.end() ||
            !parent->is_number_integer() || translation == bone.end() || rotation == bone.end()) {
            return invalidClip<MotionClip>("each bone needs a name, a parent and a rest translation and rotation");
        }
        const auto index = parent->get<std::int32_t>();
        const auto restTranslation = readVector(*translation);
        const auto restRotation = rotation->size() == 4 ? readQuaternion(*rotation, 0) : std::nullopt;
        const bool root = clip.m_skeleton.m_parents.empty();
        if ((root && index != -1) ||
            (!root && (index < 0 || static_cast<std::size_t>(index) >= clip.m_skeleton.m_names.size())) ||
            !restTranslation || !restRotation) {
            return invalidClip<MotionClip>("bone '" + readString(bone, "name") + "' has a wrong parent or rest");
        }
        clip.m_skeleton.m_names.push_back(readString(bone, "name"));
        clip.m_skeleton.m_parents.push_back(index);
        clip.m_skeleton.m_rest.push_back(RigidTransform{*restRotation, *restTranslation});
    }
    const std::size_t count = clip.m_skeleton.m_names.size();
    const auto positions = document.find("rootPositions");
    const auto rotations = document.find("rotations");
    if (positions == document.end() || rotations == document.end() || !positions->is_array() ||
        !rotations->is_array() || positions->size() != rotations->size()) {
        return invalidClip<MotionClip>("rootPositions and rotations must be arrays with one entry per frame");
    }
    for (std::size_t frame = 0; frame < positions->size(); ++frame) {
        const auto position = readVector((*positions)[frame]);
        const Json& frameRotation = (*rotations)[frame];
        if (!position || !frameRotation.is_array() || frameRotation.size() != count * 4) {
            return invalidClip<MotionClip>("frame " + std::to_string(frame) + " has a wrong position or rotations");
        }
        clip.m_rootPositions.push_back(*position);
        for (std::size_t bone = 0; bone < count; ++bone) {
            const auto rotation = readQuaternion(frameRotation, bone * 4);
            if (!rotation) {
                return invalidClip<MotionClip>("frame " + std::to_string(frame) + " has a rotation that is not unit");
            }
            clip.m_rotations.push_back(*rotation);
        }
    }
    if (const auto contacts = document.find("contacts"); contacts != document.end()) {
        if (!contacts->is_array() || (!contacts->empty() && contacts->size() != positions->size())) {
            return invalidClip<MotionClip>("contacts must have one entry per frame");
        }
        for (const Json& frame : *contacts) {
            if (!frame.is_array() || frame.size() != FOOT_POINT_COUNT ||
                !std::ranges::all_of(frame, [](const Json& value) { return value.is_boolean(); })) {
                return invalidClip<MotionClip>("each frame's contacts must be four booleans");
            }
            clip.m_contacts.push_back(
                {frame[0].get<bool>(), frame[1].get<bool>(), frame[2].get<bool>(), frame[3].get<bool>()});
        }
    }
    return ToolResult<MotionClip>::success(std::move(clip));
}

double rotationAngle(const Mat3d& rotation) {
    const Quatd q = Common::normalize(Common::toQuat(rotation));
    return 2.0 * std::atan2(std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z), std::abs(q.w));
}

Mat3d slerp(const Mat3d& a, const Mat3d& b, double t) {
    const Quatd from = Common::normalize(Common::toQuat(a));
    Quatd to = Common::normalize(Common::toQuat(b));
    double cosine = from.x * to.x + from.y * to.y + from.z * to.z + from.w * to.w;
    if (cosine < 0.0) {
        to = Quatd{-to.x, -to.y, -to.z, -to.w};
        cosine = -cosine;
    }
    double weightFrom = 1.0 - t;
    double weightTo = t;
    if (cosine < 1.0 - 1e-9) {
        const double angle = std::acos(std::min(cosine, 1.0));
        const double sine = std::sin(angle);
        weightFrom = std::sin((1.0 - t) * angle) / sine;
        weightTo = std::sin(t * angle) / sine;
    }
    return Common::toMat3(Common::normalize(Quatd{
        weightFrom * from.x + weightTo * to.x,
        weightFrom * from.y + weightTo * to.y,
        weightFrom * from.z + weightTo * to.z,
        weightFrom * from.w + weightTo * to.w}));
}

Mat3d rotationBetween(const Vec3d& from, const Vec3d& to) {
    const Vec3d axis = Common::cross(from, to);
    const double sine = Common::length(axis);
    const double cosine = Common::dot(from, to);
    if (sine < PARALLEL_TOLERANCE) {
        if (cosine > 0.0) {
            return Mat3d{};
        }
        const Vec3d helper = std::abs(from.x) < 0.9 ? Vec3d{1.0, 0.0, 0.0} : Vec3d{0.0, 1.0, 0.0};
        return axisAngle(Common::normalize(Common::cross(from, helper)), std::acos(-1.0));
    }
    return axisAngle(axis / sine, std::atan2(sine, cosine));
}

}  // namespace MakersDozen::Tools::Motion
