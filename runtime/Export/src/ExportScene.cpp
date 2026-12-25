#include "MakersDozen/Export/ExportScene.h"

#include <algorithm>
#include <string_view>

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

bool isWhole(const Mesh& mesh, std::size_t materials, std::size_t joints) {
    const std::size_t points = mesh.m_points.size();
    return mesh.m_material < materials && mesh.m_normals.size() == points && mesh.m_influences.size() == points &&
           mesh.m_triangles.size() % 3 == 0 &&
           std::ranges::all_of(mesh.m_vertices, [&](const Mesh::Vertex& vertex) { return vertex.m_point < points; }) &&
           std::ranges::all_of(mesh.m_triangles, [&](std::uint32_t at) { return at < mesh.m_vertices.size(); }) &&
           std::ranges::all_of(mesh.m_influences, [&](const Influences& influences) {
               return std::ranges::all_of(influences.m_joints, [&](std::uint16_t joint) { return joint < joints; });
           });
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
    for (const Mesh& mesh : character.m_meshes) {
        if (!isWhole(mesh, character.m_materials.size(), joints)) {
            return refuse("brokenMesh", mesh.m_name);
        }
    }
    for (const Clip& clip : character.m_clips) {
        if (!isWhole(clip, joints)) {
            return refuse("brokenClip", clip.m_name);
        }
    }
    return true;
}

}  // namespace MakersDozen::Export
