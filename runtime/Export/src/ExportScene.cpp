#include "MakersDozen/Export/ExportScene.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"

namespace MakersDozen::Export {

namespace {

constexpr std::string_view TAG = "Export";
constexpr std::size_t TURN_DIMENSIONS = 4;
constexpr std::size_t PLACE_DIMENSIONS = 3;
constexpr std::size_t SIZE_DIMENSIONS = 1;

bool isThere(const std::optional<std::size_t>& place, std::size_t count) {
    return !place.has_value() || *place < count;
}

bool isWhole(const Material& material, std::size_t images) {
    return isThere(material.m_colours, images) && isThere(material.m_normals, images) &&
           isThere(material.m_finish, images);
}

bool isWhole(const std::vector<Influences>& influences, std::size_t joints) {
    return std::ranges::all_of(influences, [&](const Influences& point) {
        return std::ranges::all_of(point.m_joints, [&](std::uint16_t joint) { return joint < joints; });
    });
}

bool isWhole(const Mesh& mesh, std::size_t materials, std::size_t joints) {
    const std::size_t points = mesh.m_points.size();
    return mesh.m_material < materials && mesh.m_normals.size() == points && mesh.m_influences.size() == points &&
           mesh.m_triangles.size() % 3 == 0 &&
           std::ranges::all_of(mesh.m_vertices, [&](const Mesh::Vertex& vertex) { return vertex.m_point < points; }) &&
           std::ranges::all_of(mesh.m_triangles, [&](std::uint32_t at) { return at < mesh.m_vertices.size(); }) &&
           isWhole(mesh.m_influences, joints);
}

bool isWhole(const Strands& strands, std::size_t joints) {
    const std::size_t points = strands.m_points.size();
    return strands.m_radii.size() == points && strands.m_colours.size() == points &&
           strands.m_influences.size() == points && std::ranges::is_sorted(strands.m_starts) &&
           !strands.m_starts.empty() && strands.m_starts.front() == 0 && strands.m_starts.back() == points &&
           isWhole(strands.m_influences, joints);
}

bool isWhole(const Curve& curve, std::size_t dimensions) {
    const std::size_t numbers = curve.keys() * dimensions;
    return (curve.keys() == 0 || curve.m_dimensions == dimensions) && curve.m_values.size() == numbers &&
           curve.m_slopes.size() == numbers;
}

bool isWhole(const Clip& clip, std::size_t joints) {
    return std::ranges::all_of(clip.m_tracks, [&](const Track& track) {
        return track.m_joint < joints && isWhole(track.m_turn, TURN_DIMENSIONS) &&
               isWhole(track.m_place, PLACE_DIMENSIONS) && isWhole(track.m_size, SIZE_DIMENSIONS);
    });
}

}  // namespace

void dropIdleJoints(Character& character) {
    std::vector<bool> isKept;
    std::ranges::transform(character.m_joints, std::back_inserter(isKept), [](const Joint& joint) {
        return joint.m_kind == JointKind::BONE;
    });
    const auto keep = [&](const std::vector<Influences>& influences) {
        for (const Influences& point : influences) {
            for (std::size_t slot = 0; slot < MOST_INFLUENCES; ++slot) {
                if (point.m_weights[slot] > 0.0f) {
                    isKept[point.m_joints[slot]] = true;
                }
            }
        }
    };
    keep(character.m_strands.m_influences);
    std::vector<std::vector<Influences>*> all{&character.m_strands.m_influences};
    for (Level& level : character.m_levels) {
        for (Mesh& mesh : level.m_meshes) {
            keep(mesh.m_influences);
            all.push_back(&mesh.m_influences);
        }
    }
    for (std::size_t joint = character.m_joints.size(); joint-- > 0;) {
        if (const std::optional<std::size_t>& parent = character.m_joints[joint].m_parent;
            isKept[joint] && parent.has_value()) {
            isKept[*parent] = true;
        }
    }
    std::vector<Joint> joints;
    std::vector<std::size_t> places(character.m_joints.size());
    for (std::size_t joint = 0; joint < places.size(); ++joint) {
        if (!isKept[joint]) {
            continue;
        }
        places[joint] = joints.size();
        joints.push_back(std::move(character.m_joints[joint]));
        if (std::optional<std::size_t>& parent = joints.back().m_parent; parent.has_value()) {
            parent = places[*parent];
        }
    }
    character.m_joints = std::move(joints);
    for (std::vector<Influences>* const influences : all) {
        for (Influences& point : *influences) {
            for (std::uint16_t& joint : point.m_joints) {
                joint = static_cast<std::uint16_t>(places[joint]);
            }
        }
    }
    for (Clip& clip : character.m_clips) {
        std::erase_if(clip.m_tracks, [&](const Track& track) { return !isKept[track.m_joint]; });
        for (Track& track : clip.m_tracks) {
            track.m_joint = places[track.m_joint];
        }
    }
}

std::string levelName(const std::string& name, std::size_t level) {
    return name + "_LOD" + std::to_string(level);
}

bool isComplete(const Character& character) {
    const std::size_t joints = character.m_joints.size();
    const auto refuse = [](std::string_view reason, std::string_view name) {
        JUNK_LOG_ERROR(TAG, "exportCharacterFailed: reason=", reason, ", name=", name);
        return false;
    };
    for (std::size_t joint = 0; joint < joints; ++joint) {
        if (!isThere(character.m_joints[joint].m_parent, joint)) {
            return refuse("jointBeforeParent", character.m_joints[joint].m_name);
        }
    }
    for (const Material& material : character.m_materials) {
        if (!isWhole(material, character.m_images.size())) {
            return refuse("noSuchImage", material.m_name);
        }
    }
    if (character.m_levels.empty()) {
        return refuse("noLevel", character.m_name);
    }
    for (const Level& level : character.m_levels) {
        for (const Mesh& mesh : level.m_meshes) {
            if (!isWhole(mesh, character.m_materials.size(), joints)) {
                return refuse("brokenMesh", mesh.m_name);
            }
        }
    }
    if (!isWhole(character.m_strands, joints)) {
        return refuse("brokenStrands", character.m_name);
    }
    for (const Clip& clip : character.m_clips) {
        if (!isWhole(clip, joints)) {
            return refuse("brokenClip", clip.m_name);
        }
    }
    return true;
}

}  // namespace MakersDozen::Export
