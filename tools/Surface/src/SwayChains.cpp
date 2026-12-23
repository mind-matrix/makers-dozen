#include "MakersDozen/Tools/Surface/SwayChains.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <span>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr double LINK_LENGTH = 0.04;
constexpr std::size_t MIN_LINKS = 4;
constexpr std::size_t MAX_LINKS = 6;
constexpr double RESTING_METRES = 0.015;
constexpr double MIN_HANG = 0.015;
constexpr double FADE_METRES = 0.01;
constexpr std::size_t GROUPING_ROUNDS = 8;
constexpr double WELD_METRES = 1.0e-6;
constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr std::size_t COLLIDER_ANCESTORS = 2;
constexpr double COLLIDER_CLEARANCE = 0.9;
constexpr double MIN_COLLIDER_RADIUS = 0.01;
constexpr std::uint32_t NOWHERE = std::numeric_limits<std::uint32_t>::max();

struct Chain {
    std::uint32_t m_root = 0;
    std::size_t m_links = 0;
    double m_hang = 0.0;
    std::vector<std::uint16_t> m_joints;
};

/// The free vertices of a swaying surface: how far each hangs from the body along the surface, and where its way
/// leaves the body.
struct Hanging {
    std::vector<std::size_t> m_vertices;
    std::vector<double> m_hangs;
    std::vector<Common::Vec3d> m_departures;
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

/// Points filed under the cells of a grid `cell` metres wide, to find those near a place.
class PointGrid {
public:
    PointGrid(std::vector<Common::Vec3d> points, double cell) : m_points(std::move(points)), m_cell(cell) {
        for (std::size_t point = 0; point < m_points.size(); ++point) {
            m_cells[keyOf(m_points[point])].push_back(point);
        }
    }

    /// The nearest point within one cell of `place`'s cell, if any.
    [[nodiscard]] std::optional<std::size_t> nearest(const Common::Vec3d& place) const {
        std::optional<std::size_t> best;
        double bestDistance = std::numeric_limits<double>::max();
        const std::array<std::int64_t, 3> centre = cellOf(place);
        for (std::int64_t x = centre[0] - 1; x <= centre[0] + 1; ++x) {
            for (std::int64_t y = centre[1] - 1; y <= centre[1] + 1; ++y) {
                for (std::int64_t z = centre[2] - 1; z <= centre[2] + 1; ++z) {
                    const auto found = m_cells.find(key({x, y, z}));
                    if (found == m_cells.end()) {
                        continue;
                    }
                    for (const std::size_t point : found->second) {
                        const double distance = Common::length(m_points[point] - place);
                        if (distance < bestDistance) {
                            bestDistance = distance;
                            best = point;
                        }
                    }
                }
            }
        }
        return best;
    }

    /// A point near `place`: the nearest within one cell of its cell when there is one, else the nearest of all; none
    /// when there are no points.
    [[nodiscard]] std::optional<std::size_t> nearby(const Common::Vec3d& place) const {
        if (const std::optional<std::size_t> near = nearest(place)) {
            return near;
        }
        std::optional<std::size_t> best;
        double bestDistance = std::numeric_limits<double>::max();
        for (std::size_t point = 0; point < m_points.size(); ++point) {
            const double distance = Common::length(m_points[point] - place);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = point;
            }
        }
        return best;
    }

    [[nodiscard]] const Common::Vec3d& point(std::size_t index) const {
        return m_points[index];
    }

private:
    [[nodiscard]] std::array<std::int64_t, 3> cellOf(const Common::Vec3d& place) const {
        return {
            static_cast<std::int64_t>(std::floor(place.x / m_cell)),
            static_cast<std::int64_t>(std::floor(place.y / m_cell)),
            static_cast<std::int64_t>(std::floor(place.z / m_cell))};
    }

    [[nodiscard]] std::uint64_t keyOf(const Common::Vec3d& place) const {
        return key(cellOf(place));
    }

    static std::uint64_t key(const std::array<std::int64_t, 3>& cell) {
        constexpr std::uint64_t BITS = 21;
        constexpr std::uint64_t MASK = (std::uint64_t{1} << BITS) - 1;
        return (static_cast<std::uint64_t>(cell[0]) & MASK) | ((static_cast<std::uint64_t>(cell[1]) & MASK) << BITS) |
               ((static_cast<std::uint64_t>(cell[2]) & MASK) << (2 * BITS));
    }

    std::vector<Common::Vec3d> m_points;
    double m_cell;
    std::unordered_map<std::uint64_t, std::vector<std::size_t>> m_cells;
};

/// How far each vertex of `surface` hangs from the body along the surface, by the shortest way over `indices` from the
/// vertices resting on the skin that `followed` carries most.
Hanging hangingOf(
    const Character::Skeleton& skeleton,
    const Character::CharacterMesh& mesh,
    std::span<const std::uint32_t> vertexSurfaces,
    std::span<const std::uint32_t> indices,
    std::uint32_t surface,
    std::uint32_t followed) {
    std::vector<Common::Vec3d> skin;
    std::vector<std::size_t> members;
    for (std::size_t vertex = 0; vertex < mesh.m_vertices.size(); ++vertex) {
        if (vertexSurfaces[vertex] == SKIN_SURFACE && dominantBone(skeleton, mesh.m_vertices[vertex]) == followed) {
            skin.push_back(toVec(mesh.m_vertices[vertex].m_position));
        } else if (vertexSurfaces[vertex] == surface) {
            members.push_back(vertex);
        }
    }
    const PointGrid skinGrid(std::move(skin), RESTING_METRES);
    std::map<std::tuple<std::int64_t, std::int64_t, std::int64_t>, std::uint32_t> positions;
    std::vector<std::uint32_t> welded(mesh.m_vertices.size(), NOWHERE);
    std::vector<Common::Vec3d> places;
    for (const std::size_t vertex : members) {
        const Common::Vec3d place = toVec(mesh.m_vertices[vertex].m_position);
        const auto quantised = [](double value) { return std::llround(value / WELD_METRES); };
        const auto [found, added] = positions.try_emplace(
            {quantised(place.x), quantised(place.y), quantised(place.z)}, static_cast<std::uint32_t>(places.size()));
        if (added) {
            places.push_back(place);
        }
        welded[vertex] = found->second;
    }
    std::vector<std::vector<std::uint32_t>> neighbours(places.size());
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        for (std::size_t from = 0; from < TRIANGLE_CORNERS; ++from) {
            for (std::size_t to = 0; to < TRIANGLE_CORNERS; ++to) {
                const std::uint32_t a = welded[indices[corner + from]];
                const std::uint32_t b = welded[indices[corner + to]];
                if (from != to && a != NOWHERE && b != NOWHERE) {
                    neighbours[a].push_back(b);
                }
            }
        }
    }
    std::vector<double> hangs(places.size(), std::numeric_limits<double>::infinity());
    std::vector<std::uint32_t> departures(places.size(), NOWHERE);
    using Entry = std::pair<double, std::uint32_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
    for (std::uint32_t place = 0; place < places.size(); ++place) {
        const std::optional<std::size_t> touching = skinGrid.nearest(places[place]);
        if (touching && Common::length(skinGrid.point(*touching) - places[place]) <= RESTING_METRES) {
            hangs[place] = 0.0;
            departures[place] = place;
            open.emplace(0.0, place);
        }
    }
    while (!open.empty()) {
        const auto [hang, place] = open.top();
        open.pop();
        if (hang > hangs[place]) {
            continue;
        }
        for (const std::uint32_t next : neighbours[place]) {
            const double further = hang + Common::length(places[next] - places[place]);
            if (further < hangs[next]) {
                hangs[next] = further;
                departures[next] = departures[place];
                open.emplace(further, next);
            }
        }
    }
    std::vector<Common::Vec3d> reachedPlaces;
    std::vector<std::uint32_t> reachedIndices;
    for (std::uint32_t place = 0; place < places.size(); ++place) {
        if (departures[place] != NOWHERE) {
            reachedPlaces.push_back(places[place]);
            reachedIndices.push_back(place);
        }
    }
    Hanging hanging;
    if (reachedPlaces.empty()) {
        return hanging;
    }
    const PointGrid reached(reachedPlaces, LINK_LENGTH);
    for (const std::size_t vertex : members) {
        std::uint32_t place = welded[vertex];
        double hang = hangs[place];
        if (departures[place] == NOWHERE) {
            const std::uint32_t nearest = reachedIndices[*reached.nearby(places[place])];
            hang = hangs[nearest] + Common::length(places[nearest] - places[place]);
            place = nearest;
        }
        if (hang > 0.0) {
            hanging.m_vertices.push_back(vertex);
            hanging.m_hangs.push_back(hang);
            hanging.m_departures.push_back(places[departures[place]]);
        }
    }
    return hanging;
}

/// The point of `points` nearest `place`.
Common::Vec3d nearestOf(std::span<const Common::Vec3d> points, const Common::Vec3d& place) {
    return *std::ranges::min_element(
        points, {}, [&](const Common::Vec3d& point) { return Common::length(point - place); });
}

/// Gathers `points` into up to `count` groups: seeds chosen far apart, the first the point that `first` names, then
/// each point moved to the nearest group's centre `GROUPING_ROUNDS` times, and each centre then moved to the nearest
/// point. Returns the centres.
std::vector<Common::Vec3d> groupCentres(std::span<const Common::Vec3d> points, std::size_t first, std::size_t count) {
    std::vector<Common::Vec3d> centres{points[first]};
    std::vector<double> distances(points.size(), std::numeric_limits<double>::max());
    while (centres.size() < count) {
        for (std::size_t point = 0; point < points.size(); ++point) {
            distances[point] = std::min(distances[point], Common::length(points[point] - centres.back()));
        }
        const auto farthest = std::ranges::max_element(distances);
        centres.push_back(points[static_cast<std::size_t>(farthest - distances.begin())]);
    }
    for (std::size_t round = 0; round < GROUPING_ROUNDS; ++round) {
        std::vector<Common::Vec3d> sums(centres.size(), Common::Vec3d{});
        std::vector<std::size_t> counts(centres.size(), 0);
        for (const Common::Vec3d& point : points) {
            std::size_t nearest = 0;
            for (std::size_t centre = 1; centre < centres.size(); ++centre) {
                if (Common::length(point - centres[centre]) < Common::length(point - centres[nearest])) {
                    nearest = centre;
                }
            }
            sums[nearest] = sums[nearest] + point;
            ++counts[nearest];
        }
        for (std::size_t centre = 0; centre < centres.size(); ++centre) {
            if (counts[centre] > 0) {
                centres[centre] = sums[centre] / static_cast<double>(counts[centre]);
            }
        }
    }
    for (Common::Vec3d& centre : centres) {
        centre = nearestOf(points, centre);
    }
    return centres;
}

/// The two groups whose centres lie nearest `departure`, the nearest first; the second is absent with one group.
std::pair<std::size_t, std::optional<std::size_t>> nearestGroups(
    std::span<const Common::Vec3d> centres,
    const Common::Vec3d& departure) {
    std::size_t nearest = 0;
    std::optional<std::size_t> next;
    for (std::size_t centre = 1; centre < centres.size(); ++centre) {
        const double distance = Common::length(departure - centres[centre]);
        if (distance < Common::length(departure - centres[nearest])) {
            next = nearest;
            nearest = centre;
        } else if (!next || distance < Common::length(departure - centres[*next])) {
            next = centre;
        }
    }
    return {nearest, next};
}

std::vector<std::optional<Chain>> hangChains(
    Character::Skeleton& skeleton,
    const Hanging& hanging,
    const std::vector<Common::Vec3d>& centres,
    const SwaySurface& surface,
    std::uint32_t followed,
    const Character::CharacterMesh& mesh,
    SwayRig& rig) {
    const std::size_t groups = centres.size();
    std::vector<std::vector<std::size_t>> members(groups);
    std::vector<double> hangs(groups, 0.0);
    for (std::size_t free = 0; free < hanging.m_vertices.size(); ++free) {
        const std::size_t group = nearestGroups(centres, hanging.m_departures[free]).first;
        members[group].push_back(free);
        hangs[group] = std::max(hangs[group], hanging.m_hangs[free]);
    }
    const Common::Mat3d& rotation = skeleton.m_restPoses[followed].rotation;
    std::vector<std::optional<Chain>> chains(groups);
    for (std::size_t group = 0; group < groups; ++group) {
        if (hangs[group] < MIN_HANG) {
            continue;
        }
        const std::size_t links = std::clamp<std::size_t>(
            static_cast<std::size_t>(std::ceil(hangs[group] / LINK_LENGTH)), MIN_LINKS, MAX_LINKS);
        const double link = hangs[group] / static_cast<double>(links);
        Common::Vec3d previous = centres[group];
        std::uint32_t parent = followed;
        Chain chain{.m_root = 0, .m_links = links, .m_hang = hangs[group], .m_joints = {}};
        for (std::size_t level = 0; level <= links; ++level) {
            Common::Vec3d position = previous;
            if (level > 0) {
                const double target = link * static_cast<double>(level);
                std::vector<Common::Vec3d> near;
                for (const std::size_t free : members[group]) {
                    if (std::abs(hanging.m_hangs[free] - target) <= 0.5 * link) {
                        near.push_back(toVec(mesh.m_vertices[hanging.m_vertices[free]].m_position));
                    }
                }
                if (!near.empty()) {
                    Common::Vec3d sum{};
                    for (const Common::Vec3d& point : near) {
                        sum = sum + point;
                    }
                    position = nearestOf(near, sum / static_cast<double>(near.size()));
                }
            }
            parent = addBone(
                skeleton,
                surface.m_name + "_guide" + std::to_string(group) + "_" + std::to_string(level),
                parent,
                rotation,
                position);
            if (level == 0) {
                chain.m_root = parent;
            } else {
                chain.m_joints.push_back(addJoint(skeleton, parent));
            }
            previous = position;
        }
        rig.m_chains.push_back(SwayChain{
            .m_root = chain.m_root,
            .m_bones = static_cast<std::uint32_t>(links + 1),
            .m_stiffness = surface.m_stiffness,
            .m_damping = surface.m_damping,
            .m_gravity = surface.m_gravity,
            .m_drag = surface.m_drag});
        chains[group] = std::move(chain);
    }
    return chains;
}

std::uint16_t jointOf(Character::Skeleton& skeleton, std::uint32_t bone) {
    const auto found = std::ranges::find(skeleton.m_joints, bone);
    if (found != skeleton.m_joints.end()) {
        return static_cast<std::uint16_t>(found - skeleton.m_joints.begin());
    }
    return addJoint(skeleton, bone);
}

void weighChainBones(
    const Chain& chain,
    double hang,
    float share,
    std::uint16_t followedJoint,
    std::vector<std::pair<std::uint32_t, float>>& influences) {
    const double along = std::min(hang / chain.m_hang, 1.0) * static_cast<double>(chain.m_links);
    const std::size_t link = std::min(static_cast<std::size_t>(along), chain.m_links - 1);
    const auto lower = static_cast<float>(along - static_cast<double>(link));
    influences.emplace_back(link == 0 ? followedJoint : chain.m_joints[link - 1], share * (1.0f - lower));
    influences.emplace_back(chain.m_joints[link], share * lower);
}

void moveWeights(
    Character::CharacterMesh& mesh,
    const Hanging& hanging,
    const std::vector<Common::Vec3d>& centres,
    const std::vector<std::optional<Chain>>& chains,
    std::uint16_t followedJoint) {
    for (std::size_t free = 0; free < hanging.m_vertices.size(); ++free) {
        Character::MeshVertex& vertex = mesh.m_vertices[hanging.m_vertices[free]];
        const auto [nearest, next] = nearestGroups(centres, hanging.m_departures[free]);
        std::vector<std::pair<std::size_t, float>> groups{{nearest, 1.0f}};
        if (next) {
            const double near = Common::length(hanging.m_departures[free] - centres[nearest]);
            const double far = Common::length(hanging.m_departures[free] - centres[*next]);
            const double total = near * near + far * far;
            if (total > 0.0) {
                groups = {
                    {nearest, static_cast<float>(far * far / total)}, {*next, static_cast<float>(near * near / total)}};
            }
        }
        const auto fade = static_cast<float>(std::min(hanging.m_hangs[free] / FADE_METRES, 1.0));
        std::vector<std::pair<std::uint32_t, float>> influences;
        float moved = 0.0f;
        for (const auto& [group, share] : groups) {
            if (chains[group].has_value() && share > 0.0f) {
                weighChainBones(*chains[group], hanging.m_hangs[free], fade * share, followedJoint, influences);
                moved += fade * share;
            }
        }
        if (moved == 0.0f) {
            continue;
        }
        for (std::size_t influence = 0; influence < vertex.m_joints.size(); ++influence) {
            influences.emplace_back(vertex.m_joints[influence], (1.0f - moved) * vertex.m_weights[influence]);
        }
        std::tie(vertex.m_joints, vertex.m_weights) = Character::strongestInfluences(influences, vertex.m_joints[0]);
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
    std::span<const std::uint32_t> indices,
    std::span<const SwaySurface> surfaces) {
    SwayRig rig;
    std::vector<std::uint32_t> followedBones;
    for (const SwaySurface& surface : surfaces) {
        const std::optional<std::uint32_t> followed = followedBone(skeleton, mesh, vertexSurfaces, surface.m_surface);
        if (!followed.has_value() || surface.m_guides == 0) {
            continue;
        }
        const Hanging hanging = hangingOf(skeleton, mesh, vertexSurfaces, indices, surface.m_surface, *followed);
        if (hanging.m_vertices.empty()) {
            continue;
        }
        const auto deepest =
            static_cast<std::size_t>(std::ranges::max_element(hanging.m_hangs) - hanging.m_hangs.begin());
        const std::vector<Common::Vec3d> centres = groupCentres(hanging.m_departures, deepest, surface.m_guides);
        const std::size_t firstChain = rig.m_chains.size();
        const std::vector<std::optional<Chain>> chains =
            hangChains(skeleton, hanging, centres, surface, *followed, mesh, rig);
        if (rig.m_chains.size() == firstChain) {
            continue;
        }
        moveWeights(mesh, hanging, centres, chains, jointOf(skeleton, *followed));
        followedBones.push_back(*followed);
    }
    addColliders(skeleton, mesh, vertexSurfaces, followedBones, rig);
    return rig;
}

}  // namespace MakersDozen::Tools::Surface
