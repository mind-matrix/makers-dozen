#include "MakersDozen/Tools/Motion/FbxReader.h"

#include <ufbx.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

/// How much of a frame the end of an animation may fall short of its last frame.
constexpr double FRAME_TOLERANCE = 1e-3;

using Scene = std::unique_ptr<ufbx_scene, decltype(&ufbx_free_scene)>;

ToolResult<MotionTake> invalid(std::string reason) {
    return Common::toolFailure<MotionTake>(ToolErrorCode::INVALID_DATA, std::move(reason));
}

std::string describe(const ufbx_error& error) {
    std::array<char, UFBX_ERROR_INFO_LENGTH + 128> text{};
    ufbx_format_error(text.data(), text.size(), &error);
    const std::string all(text.data());
    return all.substr(0, all.find('\n'));
}

std::string toText(const ufbx_string& text) {
    return std::string(text.data, text.length);
}

Vec3d toVector(const ufbx_vec3& vector) {
    return Vec3d{vector.x, vector.y, vector.z};
}

/// `matrix` without its scale.
RigidTransform toRigid(const ufbx_matrix& matrix) {
    const ufbx_transform transform = ufbx_matrix_to_transform(&matrix);
    const auto column = [&](const ufbx_vec3& axis) {
        return toVector(ufbx_quat_rotate_vec3(transform.rotation, axis));
    };
    return RigidTransform{
        Common::fromColumns(column({1.0, 0.0, 0.0}), column({0.0, 1.0, 0.0}), column({0.0, 0.0, 1.0})),
        toVector(transform.translation)};
}

/// The bones of `scene` and the nodes above them, parents first, without the scene's own root.
std::vector<const ufbx_node*> findJoints(const ufbx_scene& scene) {
    std::vector<bool> isJoint(scene.nodes.count);
    for (const ufbx_node* bone : scene.nodes) {
        if (bone->bone == nullptr) {
            continue;
        }
        for (const ufbx_node* node = bone; node != nullptr && !node->is_root; node = node->parent) {
            isJoint[node->typed_id] = true;
        }
    }
    std::vector<const ufbx_node*> joints;
    for (const ufbx_node* node : scene.nodes) {
        if (isJoint[node->typed_id]) {
            joints.push_back(node);
        }
    }
    std::ranges::stable_sort(joints, {}, &ufbx_node::node_depth);
    return joints;
}

/// Where the bind pose puts `node` in the world.
const ufbx_matrix* bindMatrix(const ufbx_node& node) {
    if (node.bind_pose == nullptr) {
        return nullptr;
    }
    for (const ufbx_bone_pose& pose : node.bind_pose->bone_poses) {
        if (pose.bone_node == &node) {
            return &pose.bone_to_world;
        }
    }
    return nullptr;
}

/// A skeleton at rest: where each joint is in the world, without scale.
struct RestPose {
    std::vector<const ufbx_node*> m_joints;
    std::vector<std::int32_t> m_parents;
    std::vector<RigidTransform> m_world;
};

RestPose restPose(const ufbx_scene& scene) {
    RestPose rest;
    rest.m_joints = findJoints(scene);
    std::vector<std::int32_t> jointOf(scene.nodes.count, -1);
    std::vector<ufbx_matrix> matrices;
    for (const ufbx_node* node : rest.m_joints) {
        const std::int32_t parent = node->parent == nullptr ? -1 : jointOf[node->parent->typed_id];
        if (const ufbx_matrix* bound = bindMatrix(*node); bound != nullptr) {
            matrices.push_back(*bound);
        } else if (parent < 0) {
            matrices.push_back(node->node_to_world);
        } else {
            matrices.push_back(ufbx_matrix_mul(&matrices[static_cast<std::size_t>(parent)], &node->node_to_parent));
        }
        jointOf[node->typed_id] = static_cast<std::int32_t>(rest.m_world.size());
        rest.m_parents.push_back(parent);
        rest.m_world.push_back(toRigid(matrices.back()));
    }
    return rest;
}

/// `rest` turned joint by joint as `pose`, a rest pose of the same skeleton, on its own bone lengths.
void takePose(RestPose& rest, const RestPose& pose) {
    const std::vector<RigidTransform> own = rest.m_world;
    for (std::size_t joint = 0; joint < own.size(); ++joint) {
        const auto same = std::ranges::find_if(pose.m_joints, [&](const ufbx_node* node) {
            return toText(node->name) == toText(rest.m_joints[joint]->name);
        });
        const std::int32_t parent = rest.m_parents[joint];
        if (same != pose.m_joints.end()) {
            rest.m_world[joint].rotation =
                pose.m_world[static_cast<std::size_t>(same - pose.m_joints.begin())].rotation;
        }
        if (parent < 0) {
            continue;
        }
        const auto above = static_cast<std::size_t>(parent);
        const Mat3d turn = rest.m_world[above].rotation * Common::transpose(own[above].rotation);
        if (same == pose.m_joints.end()) {
            rest.m_world[joint].rotation = turn * own[joint].rotation;
        }
        rest.m_world[joint].translation =
            rest.m_world[above].translation + turn * (own[joint].translation - own[above].translation);
    }
}

ToolResult<Scene> loadScene(std::span<const std::byte> bytes) {
    ufbx_load_opts options{};
    options.ignore_geometry = true;
    options.ignore_embedded = true;
    ufbx_error error{};
    Scene scene(ufbx_load_memory(bytes.data(), bytes.size(), &options, &error), &ufbx_free_scene);
    if (!scene) {
        return Common::toolFailure<Scene>(ToolErrorCode::INVALID_DATA, describe(error));
    }
    if (findJoints(*scene).empty()) {
        return Common::toolFailure<Scene>(ToolErrorCode::INVALID_DATA, "the file has no bones");
    }
    return ToolResult<Scene>::success(std::move(scene));
}

/// Adds the poses of every frame of `stack` to `take`, whose rest pose is `rest`.
ToolResult<void>
addFrames(const ufbx_scene& scene, const ufbx_anim_stack& stack, const RestPose& rest, MotionTake& take) {
    const double length = (stack.time_end - stack.time_begin) / take.m_frameSeconds;
    const auto frames = static_cast<std::size_t>(std::floor(length + FRAME_TOLERANCE)) + 1;
    std::vector<RigidTransform> world(rest.m_joints.size());
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const double time = stack.time_begin + static_cast<double>(frame) * take.m_frameSeconds;
        ufbx_error error{};
        const Scene posed(ufbx_evaluate_scene(&scene, stack.anim, time, nullptr, &error), &ufbx_free_scene);
        if (!posed) {
            return Common::toolFailure<void>(ToolErrorCode::INVALID_DATA, describe(error));
        }
        for (std::size_t joint = 0; joint < world.size(); ++joint) {
            world[joint] = toRigid(posed->nodes[rest.m_joints[joint]->typed_id]->node_to_world);
            world[joint].rotation = world[joint].rotation * Common::transpose(rest.m_world[joint].rotation);
            const std::int32_t parent = rest.m_parents[joint];
            if (parent < 0) {
                take.m_poses.push_back(world[joint]);
                continue;
            }
            const RigidTransform& above = world[static_cast<std::size_t>(parent)];
            const Mat3d back = Common::transpose(above.rotation);
            take.m_poses.push_back(
                RigidTransform{back * world[joint].rotation, back * (world[joint].translation - above.translation)});
        }
    }
    return ToolResult<void>::success();
}

}  // namespace

ToolResult<MotionTake> readFbx(std::span<const std::byte> bytes, std::span<const std::byte> restBytes) {
    using Result = ToolResult<MotionTake>;
    const ToolResult<Scene> scene = loadScene(bytes);
    if (!scene) {
        return Result::failure(scene.error());
    }
    const ufbx_scene& file = *scene.value();
    if (file.anim_stacks.count == 0) {
        return invalid("the file has no animation");
    }
    const ufbx_anim_stack& stack = *file.anim_stacks[0];
    const double rate = file.settings.frames_per_second;
    if (!(rate > 0.0) || !(stack.time_end > stack.time_begin)) {
        return invalid("the file's animation has no length or no frame rate");
    }
    RestPose rest = restPose(file);
    if (!restBytes.empty()) {
        const ToolResult<Scene> other = loadScene(restBytes);
        if (!other) {
            return invalid("the rest pose's file: " + other.error().m_message);
        }
        takePose(rest, restPose(*other.value()));
    }

    MotionTake take;
    take.m_frameSeconds = 1.0 / rate;
    take.m_skeleton.m_parents = rest.m_parents;
    for (std::size_t joint = 0; joint < rest.m_joints.size(); ++joint) {
        const std::int32_t parent = rest.m_parents[joint];
        const Vec3d above = parent < 0 ? Vec3d{} : rest.m_world[static_cast<std::size_t>(parent)].translation;
        take.m_skeleton.m_names.push_back(toText(rest.m_joints[joint]->name));
        take.m_skeleton.m_offsets.push_back(rest.m_world[joint].translation - above);
    }
    if (const ToolResult<void> added = addFrames(file, stack, rest, take); !added) {
        return Result::failure(added.error());
    }
    return Result::success(std::move(take));
}

}  // namespace MakersDozen::Tools::Motion
