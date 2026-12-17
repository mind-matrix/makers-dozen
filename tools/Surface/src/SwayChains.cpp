#include "MakersDozen/Tools/Surface/SwayChains.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t SECTOR_COUNT = 8;
constexpr double SECTOR_WIDTH = 2.0 * std::numbers::pi / static_cast<double>(SECTOR_COUNT);
constexpr double LINK_LENGTH = 0.04;
constexpr std::size_t MAX_LINKS = 6;
constexpr double MIN_DROP = 0.02;
constexpr double FADE_DROP = 0.02;
constexpr std::size_t COLLIDER_ANCESTORS = 2;
constexpr double COLLIDER_CLEARANCE = 0.9;
constexpr double MIN_COLLIDER_RADIUS = 0.01;

struct Chain {
    std::uint32_t m_root = 0;
    std::size_t m_links = 0;
    double m_drop = 0.0;
};

Common::Vec3d toVec(const std::array<float, 3>& value) {
    return Common::Vec3d{value[0], value[1], value[2]};
}

std::uint32_t boneOf(const Character::Skeleton& skeleton, std::uint16_t joint) {
    return skeleton.m_joints[joint];
}

std::uint32_t dominantBone(const Character::Skeleton& skeleton, const Character::MeshVertex& vertex) {
    std::size_t strongest = 0;
    for (std::size_t influence = 1; influence < vertex.m_weights.size(); ++influence) {
        if (vertex.m_weights[influence] > vertex.m_weights[strongest]) {
            strongest = influence;
        }
    }
    return boneOf(skeleton, vertex.m_joints[strongest]);
}

std::optional<std::uint32_t> followedBone(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::uint32_t surface) {
    std::vector<double> carried(skeleton.m_names.size(), 0.0);
    bool any = false;
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        if (vertexSurfaces[vertex] != surface) {
            continue;
        }
        any = true;
        const Character::MeshVertex& meshVertex = mesh.m_vertices[vertex];
        for (std::size_t influence = 0; influence < meshVertex.m_joints.size(); ++influence) {
            carried[boneOf(skeleton, meshVertex.m_joints[influence])] += meshVertex.m_weights[influence];
        }
    }
    if (!any) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(std::max_element(carried.begin(), carried.end()) - carried.begin());
}

double azimuth(const Common::Vec3d& position, const Common::Vec3d& joint) {
    return std::atan2(position.x - joint.x, position.z - joint.z);
}

double sectorCoordinate(double angle) {
    const double coordinate = (angle + std::numbers::pi) / SECTOR_WIDTH;
    return std::fmod(coordinate + static_cast<double>(SECTOR_COUNT), static_cast<double>(SECTOR_COUNT));
}

std::size_t nearestSector(double angle) {
    return static_cast<std::size_t>(std::lround(sectorCoordinate(angle))) % SECTOR_COUNT;
}

std::uint16_t addJoint(Character::Skeleton& skeleton, std::uint32_t bone) {
    skeleton.m_joints.push_back(bone);
    return static_cast<std::uint16_t>(skeleton.m_joints.size() - 1);
}

std::uint32_t addBone(
    Character::Skeleton& skeleton,
    std::string name,
    std::uint32_t parent,
    const Common::Mat3d& rotation,
    const Common::Vec3d& position) {
    skeleton.m_names.push_back(std::move(name));
    skeleton.m_parents.push_back(static_cast<std::int32_t>(parent));
    skeleton.m_restPoses.push_back(Common::RigidTransform{.rotation = rotation, .translation = position});
    return static_cast<std::uint32_t>(skeleton.m_names.size() - 1);
}

std::optional<Common::Vec3d> middleAt(
    const Character::CharacterMesh& mesh,
    std::span<const std::size_t> sectorVertices,
    double height,
    double halfLink) {
    Common::Vec3d sum{};
    std::size_t count = 0;
    for (const std::size_t vertex : sectorVertices) {
        const Common::Vec3d position = toVec(mesh.m_vertices[vertex].m_position);
        if (std::abs(position.y - height) <= halfLink) {
            sum = sum + position;
            ++count;
        }
    }
    if (count == 0) {
        return std::nullopt;
    }
    const Common::Vec3d middle = sum / static_cast<double>(count);
    return Common::Vec3d{middle.x, height, middle.z};
}

std::vector<std::optional<Chain>> hangChains(
    Character::Skeleton& skeleton,
    const Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    const SwaySurface& surface,
    std::uint32_t followed,
    SwayRig& rig) {
    const Common::RigidTransform& rest = skeleton.m_restPoses[followed];
    const Common::Vec3d joint = rest.translation;
    std::array<std::vector<std::size_t>, SECTOR_COUNT> sectors;
    std::array<double, SECTOR_COUNT> drops{};
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        if (vertexSurfaces[vertex] != surface.m_surface) {
            continue;
        }
        const Common::Vec3d position = toVec(mesh.m_vertices[vertex].m_position);
        const std::size_t sector = nearestSector(azimuth(position, joint));
        sectors[sector].push_back(vertex);
        drops[sector] = std::max(drops[sector], joint.y - position.y);
    }
    std::vector<std::optional<Chain>> chains(SECTOR_COUNT);
    for (std::size_t sector = 0; sector < SECTOR_COUNT; ++sector) {
        if (drops[sector] < MIN_DROP) {
            continue;
        }
        const std::size_t links =
            std::clamp<std::size_t>(static_cast<std::size_t>(std::ceil(drops[sector] / LINK_LENGTH)), 1, MAX_LINKS);
        const double link = drops[sector] / static_cast<double>(links);
        std::uint32_t parent = followed;
        Common::Vec3d previous =
            middleAt(mesh, sectors[sector], joint.y, std::numeric_limits<double>::infinity()).value_or(joint);
        std::optional<std::uint32_t> root;
        for (std::size_t level = 0; level <= links; ++level) {
            const double height = joint.y - link * static_cast<double>(level);
            const std::optional<Common::Vec3d> middle = middleAt(mesh, sectors[sector], height, 0.5 * link);
            const Common::Vec3d position = middle.value_or(Common::Vec3d{previous.x, height, previous.z});
            parent = addBone(
                skeleton,
                surface.m_name + "_sway" + std::to_string(sector) + "_" + std::to_string(level),
                parent,
                rest.rotation,
                position);
            root = root.value_or(parent);
            previous = position;
        }
        chains[sector] = Chain{.m_root = *root, .m_links = links, .m_drop = drops[sector]};
        rig.m_chains.push_back(SwayChain{
            .m_root = *root, .m_bones = static_cast<std::uint32_t>(links + 1), .m_stiffness = surface.m_stiffness});
    }
    return chains;
}

void weighChainBones(
    const Chain& chain,
    double drop,
    float share,
    std::span<const std::uint16_t> chainJoints,
    std::vector<std::pair<std::uint32_t, float>>& influences) {
    const double along = std::clamp(drop / chain.m_drop, 0.0, 1.0) * static_cast<double>(chain.m_links);
    const std::size_t link = std::min(static_cast<std::size_t>(along), chain.m_links - 1);
    const auto lower = static_cast<float>(along - static_cast<double>(link));
    influences.emplace_back(chainJoints[link], share * (1.0f - lower));
    influences.emplace_back(chainJoints[link + 1], share * lower);
}

void moveWeights(
    const Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    const SwaySurface& surface,
    std::uint32_t followed,
    const std::vector<std::optional<Chain>>& chains,
    const std::vector<std::vector<std::uint16_t>>& chainJoints) {
    const Common::Vec3d joint = skeleton.m_restPoses[followed].translation;
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        Character::MeshVertex& meshVertex = mesh.m_vertices[vertex];
        const Common::Vec3d position = toVec(meshVertex.m_position);
        const double drop = joint.y - position.y;
        if (vertexSurfaces[vertex] != surface.m_surface || !(drop > 0.0)) {
            continue;
        }
        const double coordinate = sectorCoordinate(azimuth(position, joint));
        const auto before = static_cast<std::size_t>(std::floor(coordinate)) % SECTOR_COUNT;
        const auto after = (before + 1) % SECTOR_COUNT;
        const auto toAfter = static_cast<float>(coordinate - std::floor(coordinate));
        const auto fade = static_cast<float>(std::min(drop / FADE_DROP, 1.0));
        std::vector<std::pair<std::uint32_t, float>> influences;
        float moved = 0.0f;
        for (const auto& [sector, share] : {std::pair{before, 1.0f - toAfter}, std::pair{after, toAfter}}) {
            if (chains[sector].has_value() && share > 0.0f) {
                weighChainBones(*chains[sector], drop, fade * share, chainJoints[sector], influences);
                moved += fade * share;
            }
        }
        if (moved == 0.0f) {
            continue;
        }
        for (std::size_t influence = 0; influence < meshVertex.m_joints.size(); ++influence) {
            influences.emplace_back(meshVertex.m_joints[influence], (1.0f - moved) * meshVertex.m_weights[influence]);
        }
        std::tie(meshVertex.m_joints, meshVertex.m_weights) =
            Character::strongestInfluences(influences, meshVertex.m_joints[0]);
    }
}

double segmentDistance(const Common::Vec3d& point, const Common::Vec3d& start, const Common::Vec3d& end) {
    const Common::Vec3d span = end - start;
    const double squared = Common::dot(span, span);
    const double along = squared > 0.0 ? std::clamp(Common::dot(point - start, span) / squared, 0.0, 1.0) : 0.0;
    return Common::length(point - (start + along * span));
}

std::optional<SwayCollider> collider(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::uint32_t bone,
    std::optional<std::uint32_t> towards,
    std::span<const Common::Vec3d> chainPoints) {
    std::vector<Common::Vec3d> skin;
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        if (vertexSurfaces[vertex] == SKIN_SURFACE && dominantBone(skeleton, mesh.m_vertices[vertex]) == bone) {
            skin.push_back(toVec(mesh.m_vertices[vertex].m_position));
        }
    }
    if (skin.empty()) {
        return std::nullopt;
    }
    Common::Vec3d start = skeleton.m_restPoses[bone].translation;
    Common::Vec3d end = start;
    if (towards.has_value()) {
        end = skeleton.m_restPoses[*towards].translation;
    } else {
        Common::Vec3d sum{};
        for (const Common::Vec3d& point : skin) {
            sum = sum + point;
        }
        start = sum / static_cast<double>(skin.size());
        end = start;
    }
    std::vector<double> distances;
    distances.reserve(skin.size());
    for (const Common::Vec3d& point : skin) {
        distances.push_back(segmentDistance(point, start, end));
    }
    const auto middle = distances.begin() + static_cast<std::ptrdiff_t>(distances.size() / 2);
    std::nth_element(distances.begin(), middle, distances.end());
    double radius = *middle;
    for (const Common::Vec3d& point : chainPoints) {
        radius = std::min(radius, COLLIDER_CLEARANCE * segmentDistance(point, start, end));
    }
    if (radius < MIN_COLLIDER_RADIUS) {
        return std::nullopt;
    }
    const Common::RigidTransform toBone = Common::inverse(skeleton.m_restPoses[bone]);
    return SwayCollider{
        .m_bone = bone,
        .m_start = Common::transformPoint(toBone, start),
        .m_end = Common::transformPoint(toBone, end),
        .m_radius = radius};
}

void addColliders(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::span<const std::uint32_t> followedBones,
    SwayRig& rig) {
    std::vector<Common::Vec3d> chainPoints;
    for (const SwayChain& chain : rig.m_chains) {
        for (std::uint32_t bone = chain.m_root + 1; bone < chain.m_root + chain.m_bones; ++bone) {
            chainPoints.push_back(skeleton.m_restPoses[bone].translation);
        }
    }
    std::vector<std::uint32_t> done;
    for (const std::uint32_t followed : followedBones) {
        std::optional<std::uint32_t> towards;
        std::int32_t bone = static_cast<std::int32_t>(followed);
        for (std::size_t step = 0; step <= COLLIDER_ANCESTORS && bone >= 0; ++step) {
            const auto current = static_cast<std::uint32_t>(bone);
            if (std::find(done.begin(), done.end(), current) == done.end()) {
                done.push_back(current);
                if (const std::optional<SwayCollider> shape =
                        collider(skeleton, mesh, vertexSurfaces, current, towards, chainPoints)) {
                    rig.m_colliders.push_back(*shape);
                }
            }
            towards = current;
            bone = skeleton.m_parents[current];
        }
    }
}

}  // namespace

SwayRig addSwayChains(
    Character::Skeleton& skeleton,
    Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::span<const SwaySurface> surfaces) {
    SwayRig rig;
    std::vector<std::uint32_t> followedBones;
    for (const SwaySurface& surface : surfaces) {
        const std::optional<std::uint32_t> followed = followedBone(skeleton, mesh, vertexSurfaces, surface.m_surface);
        if (!followed.has_value()) {
            continue;
        }
        const std::size_t firstChain = rig.m_chains.size();
        const std::vector<std::optional<Chain>> chains =
            hangChains(skeleton, mesh, vertexSurfaces, surface, *followed, rig);
        if (rig.m_chains.size() == firstChain) {
            continue;
        }
        std::vector<std::vector<std::uint16_t>> chainJoints(SECTOR_COUNT);
        for (std::size_t sector = 0; sector < SECTOR_COUNT; ++sector) {
            if (!chains[sector].has_value()) {
                continue;
            }
            for (std::uint32_t bone = chains[sector]->m_root; bone <= chains[sector]->m_root + chains[sector]->m_links;
                 ++bone) {
                chainJoints[sector].push_back(addJoint(skeleton, bone));
            }
        }
        moveWeights(skeleton, mesh, vertexSurfaces, surface, *followed, chains, chainJoints);
        followedBones.push_back(*followed);
    }
    addColliders(skeleton, mesh, vertexSurfaces, followedBones, rig);
    return rig;
}

}  // namespace MakersDozen::Tools::Surface
