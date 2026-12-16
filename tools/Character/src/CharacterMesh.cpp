#include "MakersDozen/Tools/Character/CharacterMesh.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace MakersDozen::Tools::Character {

namespace {

constexpr std::size_t AXES = 3;
constexpr std::size_t UV_SIZE = 2;
constexpr std::size_t TRIANGLE_CORNERS = 3;

using Common::Mat3d;
using Common::RigidTransform;
using Common::Vec3d;

std::array<float, 3> toFloats(const Vec3d& v) {
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

}  // namespace

Mat3d annyToGltfRotation() {
    Mat3d rotation;
    rotation.m = {{{1.0, 0.0, 0.0}, {0.0, 0.0, 1.0}, {0.0, -1.0, 0.0}}};
    return rotation;
}

RestBody toGltfFrame(const RestBody& body) {
    const Mat3d rotation = annyToGltfRotation();
    RestBody converted;
    converted.m_vertices.reserve(body.m_vertices.size());
    double lowest = std::numeric_limits<double>::infinity();
    for (const Vec3d& vertex : body.m_vertices) {
        converted.m_vertices.push_back(rotation * vertex);
        lowest = std::min(lowest, converted.m_vertices.back().y);
    }
    if (!std::isfinite(lowest)) {
        lowest = 0.0;
    }
    const Vec3d lift{0.0, -lowest, 0.0};
    for (Vec3d& vertex : converted.m_vertices) {
        vertex = vertex + lift;
    }
    converted.m_bonePoses.reserve(body.m_bonePoses.size());
    for (const RigidTransform& pose : body.m_bonePoses) {
        converted.m_bonePoses.push_back(RigidTransform{rotation * pose.rotation, rotation * pose.translation + lift});
    }
    return converted;
}

Skeleton buildSkeleton(const AnnyModel& model, const RestBody& body, const RigReduction& reduction) {
    Skeleton skeleton;
    skeleton.m_names = model.boneLabels();
    skeleton.m_parents = model.boneParents();
    skeleton.m_restPoses = body.m_bonePoses;
    skeleton.m_joints = reduction.m_joints;
    return skeleton;
}

std::pair<std::array<std::uint16_t, MAX_INFLUENCES>, std::array<float, MAX_INFLUENCES>> strongestInfluences(
    std::span<const std::pair<std::uint32_t, float>> influences,
    std::uint16_t fallbackJoint) {
    std::vector<std::pair<std::uint32_t, float>> merged;
    for (const auto& [joint, weight] : influences) {
        if (!(weight > 0.0f)) {
            continue;
        }
        const auto found = std::ranges::find_if(merged, [joint](const auto& entry) { return entry.first == joint; });
        if (found == merged.end()) {
            merged.emplace_back(joint, weight);
        } else {
            found->second += weight;
        }
    }
    std::ranges::stable_sort(merged, [](const auto& a, const auto& b) { return a.second > b.second; });
    if (merged.size() > MAX_INFLUENCES) {
        merged.resize(MAX_INFLUENCES);
    }
    std::array<std::uint16_t, MAX_INFLUENCES> joints{};
    std::array<float, MAX_INFLUENCES> weights{};
    if (merged.empty()) {
        joints[0] = fallbackJoint;
        weights[0] = 1.0f;
        return {joints, weights};
    }
    float total = 0.0f;
    for (const auto& entry : merged) {
        total += entry.second;
    }
    for (std::size_t i = 0; i < merged.size(); ++i) {
        joints[i] = static_cast<std::uint16_t>(merged[i].first);
        weights[i] = merged[i].second / total;
    }
    return {joints, weights};
}

CharacterMesh buildBodyMesh(const AnnyModel& model, const RestBody& body, const RigReduction& reduction) {
    const std::size_t vertexCount = model.vertexCount();
    const std::span<const std::uint32_t> faces = model.faces();
    const std::span<const std::uint32_t> faceUvs = model.faceTextureCoordinates();
    const std::span<const float> uvs = model.textureCoordinates();

    std::vector<Vec3d> normals(vertexCount);
    for (std::size_t corner = 0; corner + 2 < faces.size(); corner += TRIANGLE_CORNERS) {
        const Vec3d& a = body.m_vertices[faces[corner]];
        const Vec3d& b = body.m_vertices[faces[corner + 1]];
        const Vec3d& c = body.m_vertices[faces[corner + 2]];
        const Vec3d areaNormal = Common::cross(b - a, c - a);
        for (std::size_t k = 0; k < TRIANGLE_CORNERS; ++k) {
            normals[faces[corner + k]] = normals[faces[corner + k]] + areaNormal;
        }
    }

    const std::size_t influences = model.influencesPerVertex();
    const std::span<const std::uint32_t> boneIndices = model.vertexBoneIndices();
    const std::span<const float> boneWeights = model.vertexBoneWeights();
    std::vector<std::pair<std::array<std::uint16_t, MAX_INFLUENCES>, std::array<float, MAX_INFLUENCES>>> skins;
    skins.reserve(vertexCount);
    std::vector<std::pair<std::uint32_t, float>> folded(influences);
    for (std::size_t v = 0; v < vertexCount; ++v) {
        for (std::size_t i = 0; i < influences; ++i) {
            folded[i] = {reduction.m_jointOfBone[boneIndices[v * influences + i]], boneWeights[v * influences + i]};
        }
        skins.push_back(strongestInfluences(folded, 0));
    }

    CharacterMesh mesh;
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> corners;
    mesh.m_indices.reserve(faces.size());
    for (std::size_t corner = 0; corner < faces.size(); ++corner) {
        const std::pair key{faces[corner], faceUvs[corner]};
        const auto [found, inserted] = corners.try_emplace(key, static_cast<std::uint32_t>(mesh.m_vertices.size()));
        if (inserted) {
            const std::uint32_t source = key.first;
            MeshVertex vertex;
            vertex.m_position = toFloats(body.m_vertices[source]);
            vertex.m_normal = toFloats(Common::normalize(normals[source]));
            vertex.m_uv = {uvs[key.second * UV_SIZE], 1.0f - uvs[key.second * UV_SIZE + 1]};
            vertex.m_joints = skins[source].first;
            vertex.m_weights = skins[source].second;
            vertex.m_sourceVertex = source;
            mesh.m_vertices.push_back(vertex);
        }
        mesh.m_indices.push_back(found->second);
    }
    return mesh;
}

}  // namespace MakersDozen::Tools::Character
