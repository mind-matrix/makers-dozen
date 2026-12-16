#include "MakersDozen/Tools/Motion/AsfAmcReader.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr std::string_view ROOT = "root";
constexpr std::string_view END_SUFFIX = "_end";
constexpr double DEGREES_TO_RADIANS = std::numbers::pi / 180.0;

struct Bone {
    std::string m_name;
    Vec3d m_direction{};
    double m_length = 0.0;
    std::array<double, 3> m_axisAngles{};
    std::string m_axisOrder = "XYZ";
    /// Each degree of freedom's axis (0 to 2), in the order the motion lists their values.
    std::vector<std::size_t> m_dofs;
};

struct Skeleton {
    double m_angleScale = DEGREES_TO_RADIANS;
    Bone m_root;
    /// The root's channels in motion order: 0 to 2 translation X to Z, 3 to 5 rotation X to Z.
    std::vector<std::size_t> m_rootOrder;
    Vec3d m_rootPosition{};
    std::map<std::string, Bone, std::less<>> m_bones;
    std::map<std::string, std::vector<std::string>, std::less<>> m_children;
};

[[nodiscard]] std::vector<std::string_view> splitWords(std::string_view line) {
    std::vector<std::string_view> words;
    std::size_t start = 0;
    while (start < line.size()) {
        while (start < line.size() && (line[start] == ' ' || line[start] == '\t' || line[start] == '\r' ||
                                       line[start] == '(' || line[start] == ')')) {
            ++start;
        }
        std::size_t end = start;
        while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '\r' && line[end] != '(' &&
               line[end] != ')') {
            ++end;
        }
        if (end > start) {
            words.push_back(line.substr(start, end - start));
        }
        start = end;
    }
    return words;
}

[[nodiscard]] std::vector<std::vector<std::string_view>> splitLines(std::string_view text) {
    std::vector<std::vector<std::string_view>> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        std::string_view line = text.substr(start, end - start);
        if (const std::size_t comment = line.find('#'); comment != std::string_view::npos) {
            line = line.substr(0, comment);
        }
        std::vector<std::string_view> words = splitWords(line);
        if (!words.empty()) {
            lines.push_back(std::move(words));
        }
        start = end + 1;
    }
    return lines;
}

[[nodiscard]] std::optional<double> toNumber(std::string_view word) {
    double value = 0.0;
    const std::from_chars_result result = std::from_chars(word.data(), word.data() + word.size(), value);
    if (word.empty() || result.ec != std::errc{} || result.ptr != word.data() + word.size()) {
        return std::nullopt;
    }
    return value;
}

[[nodiscard]] std::optional<std::size_t> axisIndex(char letter) {
    switch (letter) {
        case 'X':
        case 'x':
            return 0;
        case 'Y':
        case 'y':
            return 1;
        case 'Z':
        case 'z':
            return 2;
        default:
            return std::nullopt;
    }
}

[[nodiscard]] bool validOrder(std::string_view order) {
    if (order.size() != 3) {
        return false;
    }
    std::array<bool, 3> seen{};
    for (const char letter : order) {
        const std::optional<std::size_t> axis = axisIndex(letter);
        if (!axis || seen[*axis]) {
            return false;
        }
        seen[*axis] = true;
    }
    return true;
}

/// The rotation of `angles` (radians about X, Y and Z) composed in `order`, the first axis applied first.
[[nodiscard]] Mat3d composeAngles(const std::array<double, 3>& angles, std::string_view order) {
    Mat3d rotation;
    for (const char letter : order) {
        const std::size_t axis = *axisIndex(letter);
        rotation = basisRotation(axis, angles[axis]) * rotation;
    }
    return rotation;
}

template <typename T>
ToolResult<T> invalid(std::string_view file, std::string message) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, std::string(file) + ": " + std::move(message));
}

[[nodiscard]] std::optional<std::array<double, 3>> threeNumbers(const std::vector<std::string_view>& words) {
    if (words.size() < 4) {
        return std::nullopt;
    }
    std::array<double, 3> values{};
    for (std::size_t index = 0; index < 3; ++index) {
        const std::optional<double> value = toNumber(words[index + 1]);
        if (!value) {
            return std::nullopt;
        }
        values[index] = *value;
    }
    return values;
}

ToolResult<void> readRoot(const std::vector<std::string_view>& words, Skeleton& skeleton) {
    const std::string_view key = words[0];
    if (key == "order") {
        for (std::size_t index = 1; index < words.size(); ++index) {
            const std::string_view channel = words[index];
            const std::optional<std::size_t> axis = channel.size() == 2 ? axisIndex(channel[1]) : std::nullopt;
            if (!axis || (channel[0] != 'T' && channel[0] != 't' && channel[0] != 'R' && channel[0] != 'r')) {
                return invalid<void>("ASF", "the root order has an unknown channel '" + std::string(channel) + "'");
            }
            skeleton.m_rootOrder.push_back(*axis + ((channel[0] == 'R' || channel[0] == 'r') ? 3 : 0));
        }
    } else if (key == "axis") {
        if (words.size() != 2 || !validOrder(words[1])) {
            return invalid<void>("ASF", "the root axis is not an order of X, Y and Z");
        }
        skeleton.m_root.m_axisOrder = std::string(words[1]);
    } else if (key == "position" || key == "orientation") {
        const std::optional<std::array<double, 3>> values = threeNumbers(words);
        if (!values) {
            return invalid<void>("ASF", "the root " + std::string(key) + " is not three numbers");
        }
        if (key == "position") {
            skeleton.m_rootPosition = Vec3d{(*values)[0], (*values)[1], (*values)[2]};
        } else {
            skeleton.m_root.m_axisAngles = *values;
        }
    }
    return ToolResult<void>::success();
}

ToolResult<void> readBoneLine(const std::vector<std::string_view>& words, Bone& bone, bool& inLimits) {
    const std::string_view key = words[0];
    inLimits = inLimits && toNumber(key).has_value();
    if (inLimits) {
        return ToolResult<void>::success();
    }
    if (key == "name" && words.size() == 2) {
        bone.m_name = std::string(words[1]);
    } else if (key == "direction") {
        const std::optional<std::array<double, 3>> values = threeNumbers(words);
        if (!values) {
            return invalid<void>("ASF", "bone '" + bone.m_name + "' has a direction that is not three numbers");
        }
        bone.m_direction = Vec3d{(*values)[0], (*values)[1], (*values)[2]};
    } else if (key == "length") {
        const std::optional<double> value = words.size() == 2 ? toNumber(words[1]) : std::nullopt;
        if (!value) {
            return invalid<void>("ASF", "bone '" + bone.m_name + "' has a length that is not a number");
        }
        bone.m_length = *value;
    } else if (key == "axis") {
        const std::optional<std::array<double, 3>> values = threeNumbers(words);
        if (!values || words.size() != 5 || !validOrder(words[4])) {
            return invalid<void>("ASF", "bone '" + bone.m_name + "' has an axis that is not three angles and an order");
        }
        bone.m_axisAngles = *values;
        bone.m_axisOrder = std::string(words[4]);
    } else if (key == "dof") {
        for (std::size_t index = 1; index < words.size(); ++index) {
            const std::string_view dof = words[index];
            const std::optional<std::size_t> axis = dof.size() == 2 ? axisIndex(dof[1]) : std::nullopt;
            if (!axis || (dof[0] != 'r' && dof[0] != 'R')) {
                return invalid<void>(
                    "ASF",
                    "bone '" + bone.m_name + "' has the degree of freedom '" + std::string(dof) +
                        "', and only rotations are read");
            }
            bone.m_dofs.push_back(*axis);
        }
    } else if (key == "limits") {
        inLimits = true;
    }
    return ToolResult<void>::success();
}

ToolResult<Skeleton> readAsf(std::string_view text) {
    Skeleton skeleton;
    skeleton.m_root.m_name = std::string(ROOT);
    std::string section;
    std::optional<Bone> bone;
    bool inLimits = false;
    bool inHierarchy = false;
    for (const std::vector<std::string_view>& words : splitLines(text)) {
        if (words[0].starts_with(':')) {
            section = std::string(words[0]);
            continue;
        }
        if (section == ":units" && words[0] == "angle" && words.size() == 2) {
            skeleton.m_angleScale = words[1] == "rad" ? 1.0 : DEGREES_TO_RADIANS;
        } else if (section == ":root") {
            if (ToolResult<void> read = readRoot(words, skeleton); !read) {
                return ToolResult<Skeleton>::failure(read.error());
            }
        } else if (section == ":bonedata") {
            if (words[0] == "begin") {
                bone = Bone{};
                inLimits = false;
            } else if (words[0] == "end" && bone) {
                if (bone->m_name.empty() || bone->m_name == ROOT || skeleton.m_bones.contains(bone->m_name)) {
                    return invalid<Skeleton>("ASF", "a bone has no name, is named root or repeats a name");
                }
                skeleton.m_bones.emplace(bone->m_name, *bone);
                bone.reset();
            } else if (bone) {
                if (ToolResult<void> read = readBoneLine(words, *bone, inLimits); !read) {
                    return ToolResult<Skeleton>::failure(read.error());
                }
            }
        } else if (section == ":hierarchy") {
            if (words[0] == "begin") {
                inHierarchy = true;
            } else if (words[0] == "end") {
                inHierarchy = false;
            } else if (inHierarchy) {
                std::vector<std::string>& children = skeleton.m_children[std::string(words[0])];
                for (std::size_t index = 1; index < words.size(); ++index) {
                    children.emplace_back(words[index]);
                }
            }
        }
    }
    if (skeleton.m_rootOrder.empty()) {
        return invalid<Skeleton>("ASF", "the root has no order");
    }
    return ToolResult<Skeleton>::success(std::move(skeleton));
}

struct Layout {
    SourceSkeleton m_skeleton;
    /// For each joint, its bone in the ASF skeleton, or none for the root and end joints.
    std::vector<const Bone*> m_bones;
    std::map<std::string, std::size_t, std::less<>> m_jointOfBone;
};

ToolResult<Layout> layOut(const Skeleton& asf) {
    Layout layout;
    layout.m_skeleton.m_names.emplace_back(ROOT);
    layout.m_skeleton.m_parents.push_back(-1);
    layout.m_skeleton.m_offsets.push_back(asf.m_rootPosition);
    layout.m_bones.push_back(nullptr);
    std::vector<std::pair<std::string, std::size_t>> pending{{std::string(ROOT), 0}};
    for (std::size_t next = 0; next < pending.size(); ++next) {
        const auto [name, joint] = pending[next];
        const Bone* parentBone = layout.m_bones[joint];
        const Vec3d start = parentBone == nullptr ? Vec3d{} : parentBone->m_direction * parentBone->m_length;
        const auto children = asf.m_children.find(name);
        if (children == asf.m_children.end() || children->second.empty()) {
            if (parentBone != nullptr) {
                layout.m_skeleton.m_names.push_back(name + std::string(END_SUFFIX));
                layout.m_skeleton.m_parents.push_back(static_cast<std::int32_t>(joint));
                layout.m_skeleton.m_offsets.push_back(start);
                layout.m_bones.push_back(nullptr);
            }
            continue;
        }
        for (const std::string& child : children->second) {
            const auto bone = asf.m_bones.find(child);
            if (bone == asf.m_bones.end() || layout.m_jointOfBone.contains(child)) {
                return invalid<Layout>("ASF", "the hierarchy names the unknown or repeated bone '" + child + "'");
            }
            const std::size_t childJoint = layout.m_skeleton.m_names.size();
            layout.m_skeleton.m_names.push_back(child);
            layout.m_skeleton.m_parents.push_back(static_cast<std::int32_t>(joint));
            layout.m_skeleton.m_offsets.push_back(start);
            layout.m_bones.push_back(&bone->second);
            layout.m_jointOfBone.emplace(child, childJoint);
            pending.emplace_back(child, childJoint);
        }
    }
    return ToolResult<Layout>::success(std::move(layout));
}

[[nodiscard]] Mat3d boneRotation(const Bone& bone, const std::array<double, 3>& angles, double angleScale) {
    std::array<double, 3> axis = bone.m_axisAngles;
    for (double& angle : axis) {
        angle *= angleScale;
    }
    const Mat3d frame = composeAngles(axis, bone.m_axisOrder);
    return frame * composeAngles(angles, bone.m_axisOrder) * Common::transpose(frame);
}

}  // namespace

ToolResult<MotionTake> readAsfAmc(std::string_view asf, std::string_view amc, double frameSeconds) {
    if (frameSeconds <= 0.0) {
        return Common::toolFailure<MotionTake>(ToolErrorCode::INVALID_ARGUMENT, "the frame time must be positive");
    }
    ToolResult<Skeleton> skeleton = readAsf(asf);
    if (!skeleton) {
        return ToolResult<MotionTake>::failure(skeleton.error());
    }
    ToolResult<Layout> layout = layOut(skeleton.value());
    if (!layout) {
        return ToolResult<MotionTake>::failure(layout.error());
    }
    const Skeleton& bones = skeleton.value();
    MotionTake take;
    take.m_skeleton = layout.value().m_skeleton;
    take.m_frameSeconds = frameSeconds;
    const std::size_t joints = take.m_skeleton.m_names.size();

    std::vector<Common::RigidTransform> frame;
    std::vector<bool> seen;
    const auto finishFrame = [&]() -> bool {
        for (std::size_t joint = 0; joint < joints; ++joint) {
            if (layout.value().m_bones[joint] != nullptr && !layout.value().m_bones[joint]->m_dofs.empty() &&
                !seen[joint]) {
                return false;
            }
        }
        take.m_poses.insert(take.m_poses.end(), frame.begin(), frame.end());
        return true;
    };
    bool inFrame = false;
    for (const std::vector<std::string_view>& words : splitLines(amc)) {
        if (words[0].starts_with(':')) {
            continue;
        }
        if (words.size() == 1 && toNumber(words[0])) {
            if (inFrame && !finishFrame()) {
                return invalid<MotionTake>("AMC", "the frame before " + std::string(words[0]) + " lacks a bone");
            }
            frame.assign(joints, Common::RigidTransform{});
            for (std::size_t joint = 0; joint < joints; ++joint) {
                frame[joint].translation = take.m_skeleton.m_offsets[joint];
            }
            seen.assign(joints, false);
            inFrame = true;
            continue;
        }
        if (!inFrame) {
            return invalid<MotionTake>("AMC", "values come before the first frame number");
        }
        std::vector<double> values;
        for (std::size_t index = 1; index < words.size(); ++index) {
            const std::optional<double> value = toNumber(words[index]);
            if (!value) {
                return invalid<MotionTake>(
                    "AMC", "bone '" + std::string(words[0]) + "' has a value that is not a number");
            }
            values.push_back(*value);
        }
        if (words[0] == ROOT) {
            if (values.size() != bones.m_rootOrder.size()) {
                return invalid<MotionTake>("AMC", "the root has another number of values than its order");
            }
            std::array<double, 3> angles{};
            for (std::size_t index = 0; index < values.size(); ++index) {
                const std::size_t channel = bones.m_rootOrder[index];
                if (channel < 3) {
                    (channel == 0 ? frame[0].translation.x
                                  : (channel == 1 ? frame[0].translation.y : frame[0].translation.z)) = values[index];
                } else {
                    angles[channel - 3] = values[index] * bones.m_angleScale;
                }
            }
            frame[0].rotation = boneRotation(bones.m_root, angles, bones.m_angleScale);
            seen[0] = true;
            continue;
        }
        const auto joint = layout.value().m_jointOfBone.find(words[0]);
        if (joint == layout.value().m_jointOfBone.end()) {
            return invalid<MotionTake>("AMC", "the unknown bone '" + std::string(words[0]) + "'");
        }
        const Bone& bone = *layout.value().m_bones[joint->second];
        if (values.size() != bone.m_dofs.size()) {
            return invalid<MotionTake>("AMC", "bone '" + bone.m_name + "' has another number of values than its dof");
        }
        std::array<double, 3> angles{};
        for (std::size_t index = 0; index < values.size(); ++index) {
            angles[bone.m_dofs[index]] = values[index] * bones.m_angleScale;
        }
        frame[joint->second].rotation = boneRotation(bone, angles, bones.m_angleScale);
        seen[joint->second] = true;
    }
    if (inFrame && !finishFrame()) {
        return invalid<MotionTake>("AMC", "the last frame lacks a bone");
    }
    return ToolResult<MotionTake>::success(std::move(take));
}

}  // namespace MakersDozen::Tools::Motion
