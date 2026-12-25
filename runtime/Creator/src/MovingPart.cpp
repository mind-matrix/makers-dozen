#include "MakersDozen/Creator/MovingPart.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <utility>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/HairMotion.h"
#include "MakersDozen/Creator/MuscleMotion.h"
#include "MakersDozen/Creator/ShoulderMap.h"
#include "MakersDozen/Export/JointFit.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Transform;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

constexpr std::uint32_t UNUSED = 0xFFFFFFFFu;
/// The points of a muscle's joint follow the muscle at least by this share of the most any point does.
constexpr float FIRMLY = 0.6f;
/// The least a point follows a muscle, or swings, for a joint to be worth it.
constexpr float LEAST_FOLLOW = 0.05f;
/// The same as in `HumanCloth.slang`.
constexpr float FULLY_RAISED = 0.45f;
/// The same as in `HumanHair.slang`.
constexpr float DEEP = 0.07f;
constexpr float DEEPEST = 0.16f;
constexpr float LYING_DEPTH = 0.014f;
constexpr float PRESSED = 0.85f;
constexpr float LIMP = 1.0f / 127.0f;
/// How far cloth stays outside of the cloth under it at least, in metres.
constexpr float OVER_CLOTH = 0.009f;
/// How far the cloth under it pushes cloth out at most, in metres.
constexpr float MOST_PUSH = 0.012f;
/// How far beside a point of the cloth under it cloth may lie to stay outside of it, in metres.
constexpr float BESIDE = 0.012f;

/// `direction` of length 1, or `other` when it has none.
Vec3 unit(const Vec3& direction, const Vec3& other) {
    const float size = length(direction);
    return size > 1.0e-9f ? direction * (1.0f / size) : other;
}

Vec3 carried(const JointInfluences& influences, std::span<const Transform> moved, const Vec3& rest) {
    Vec3 place;
    float whole = 0.0f;
    for (std::size_t slot = 0; slot < JointInfluences::COUNT; ++slot) {
        if (influences.m_weights[slot] > 0) {
            const float weight = static_cast<float>(influences.m_weights[slot]);
            place = place + transformPoint(moved[influences.m_joints[slot]], rest) * weight;
            whole += weight;
        }
    }
    return whole > 0.0f ? place * (1.0f / whole) : rest;
}

Vec3 turned(const JointInfluences& influences, std::span<const Transform> moved, const Vec3& rest) {
    Vec3 direction;
    for (std::size_t slot = 0; slot < JointInfluences::COUNT; ++slot) {
        if (influences.m_weights[slot] > 0) {
            direction = direction + rotate(moved[influences.m_joints[slot]].rotation, rest) *
                                        static_cast<float>(influences.m_weights[slot]);
        }
    }
    return unit(direction, rest);
}

/// The bone that moves most of `points`.
std::size_t carrierOf(const Export::Mesh& mesh, std::span<const std::uint32_t> points, std::size_t bones) {
    std::vector<float> shares(bones);
    for (const std::uint32_t point : points) {
        const Export::Influences& influences = mesh.m_influences[point];
        for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
            if (influences.m_joints[slot] < bones) {
                shares[influences.m_joints[slot]] += influences.m_weights[slot];
            }
        }
    }
    return static_cast<std::size_t>(std::ranges::max_element(shares) - shares.begin());
}

/// Splits those of `points` for which `moves` says so into groups that are called `name` and a number.
template <typename Moves>
std::vector<SoftGroup> groupsOf(
    const Export::Mesh& mesh,
    const std::string& name,
    Export::JointKind kind,
    std::size_t bones,
    std::size_t most,
    const Moves& moves) {
    std::vector<std::uint32_t> chosen;
    std::vector<Vec3> places;
    for (std::uint32_t point = 0; point < mesh.m_points.size(); ++point) {
        if (moves(point)) {
            chosen.push_back(point);
            places.push_back(mesh.m_points[point]);
        }
    }
    std::vector<SoftGroup> groups;
    for (std::vector<std::uint32_t>& members : Export::groupPoints(places, most)) {
        std::ranges::transform(members, members.begin(), [&](std::uint32_t member) { return chosen[member]; });
        groups.push_back(
            {.m_name = name + std::to_string(groups.size() + 1),
             .m_kind = kind,
             .m_parent = carrierOf(mesh, members, bones),
             .m_points = std::move(members)});
    }
    return groups;
}

/// Skin over muscles that swell and lag behind.
class SkinPoints final : public PointMotionInterface {
public:
    struct Point {
        Vec3 m_rest{};
        Vec3 m_normal{};
        JointInfluences m_influences{};
        std::uint8_t m_muscle = 0;
        float m_follow = 0.0f;
        float m_along = 0.0f;
    };

    explicit SkinPoints(std::vector<Point> points) : m_points(std::move(points)) {
    }

    void follow(const SoftMotion& soft) override {
        m_soft = &soft;
    }

    Vec3 place(std::size_t point) const override {
        const Point& skin = m_points[point];
        const MuscleMotion& muscles = m_soft->muscles();
        const float swelling =
            muscles.swelling(skin.m_muscle) * skin.m_follow * (1.0f - muscles.bunching(skin.m_muscle) * skin.m_along);
        return carried(skin.m_influences, m_soft->moved(), skin.m_rest + skin.m_normal * swelling) +
               muscles.behind(skin.m_muscle) * skin.m_follow;
    }

private:
    std::vector<Point> m_points;
    const SoftMotion* m_soft = nullptr;
};

/// Cloth that swings, stays off the skin and gives way to the thighs.
class ClothPoints final : public PointMotionInterface {
public:
    struct Point {
        Vec3 m_rest{};
        JointInfluences m_influences{};
        SkinUnder m_skin{};
        NodeInfluences m_nodes{};
        float m_gap = 0.0f;
    };

    ClothPoints(std::vector<Point> points, std::size_t slot) : m_points(std::move(points)), m_slot(slot) {
    }

    void follow(const SoftMotion& soft) override {
        m_soft = &soft;
        m_thighs = soft.thighs(m_slot);
    }

    Vec3 place(std::size_t point) const override {
        const Point& cloth = m_points[point];
        const SoftMotion::Cloth& worn = m_soft->cloth(m_slot);
        const std::span<const Transform> moved = m_soft->moved();
        Vec3 place = carried(cloth.m_influences, moved, cloth.m_rest);
        for (std::size_t slot = 0; slot < cloth.m_nodes.m_nodes.size(); ++slot) {
            if (cloth.m_nodes.m_weights[slot] > 0) {
                place = place + worn.m_motion.swung(cloth.m_nodes.m_nodes[slot]) *
                                    (static_cast<float>(cloth.m_nodes.m_weights[slot]) / 255.0f);
            }
        }
        const std::array<std::int8_t, 4>& from = cloth.m_skin.m_away;
        const Vec3 away = turned(
            cloth.m_skin.m_influences,
            moved,
            Vec3{static_cast<float>(from[0]), static_cast<float>(from[1]), static_cast<float>(from[2])} * LIMP);
        const Vec3 held = carried(cloth.m_skin.m_influences, moved, cloth.m_rest);
        place = place + away * std::max(-cloth.m_gap - dot(place - held, away), 0.0f);
        const Vec3 sideways = unit({cloth.m_rest.x, 0.0f, cloth.m_rest.z}, {0.0f, 0.0f, 1.0f});
        const Vec3 aside = turned(cloth.m_influences, moved, sideways);
        for (std::size_t side = 0; side < m_thighs.size() && !cloth.m_nodes.m_isSleeve; ++side) {
            const ClothLimb& resting = worn.m_thighs[side];
            const float towards = dot(unit(resting.m_to - resting.m_from, sideways), sideways);
            const float now = dot(unit(m_thighs[side].m_to - m_thighs[side].m_from, aside), aside);
            const float raised = std::clamp((now - towards) / FULLY_RAISED, 0.0f, 1.0f);
            const float depth = depthIn(resting, cloth.m_rest) * (1.0f - raised);
            place = place + wayOut(m_thighs[side], place, aside, depth);
        }
        return place;
    }

private:
    std::vector<Point> m_points;
    std::size_t m_slot;
    const SoftMotion* m_soft = nullptr;
    std::vector<ClothLimb> m_thighs;
};

/// Points that only their influences move.
class HeldPoints final : public PointMotionInterface {
public:
    HeldPoints(std::vector<Vec3> rests, std::vector<Export::Influences> influences) :
            m_rests(std::move(rests)), m_influences(std::move(influences)) {
    }

    void follow(const SoftMotion& soft) override {
        m_soft = &soft;
    }

    Vec3 place(std::size_t point) const override {
        const Export::Influences& influences = m_influences[point];
        Vec3 place;
        for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
            if (influences.m_weights[slot] > 0.0f) {
                place = place + transformPoint(m_soft->moved()[influences.m_joints[slot]], m_rests[point]) *
                                    influences.m_weights[slot];
            }
        }
        return place;
    }

private:
    std::vector<Vec3> m_rests;
    std::vector<Export::Influences> m_influences;
    const SoftMotion* m_soft = nullptr;
};

/// Cloth that is held outside of other cloth.
class LyingPoints final : public PointMotionInterface {
public:
    using Edges = std::vector<std::array<std::uint32_t, 2>>;

    /// The point of the other cloth that a point lies over, and the edges around it.
    struct Footing {
        std::uint32_t m_point = 0;
        Edges m_edges{};
    };

    /// The other cloth is `held`, or else `under`, which has to follow on its own.
    LyingPoints(
        std::unique_ptr<PointMotionInterface> own,
        const PointMotionInterface* under,
        std::unique_ptr<PointMotionInterface> held,
        std::vector<std::optional<Footing>> footings) :
            m_own(std::move(own)),
            m_held(std::move(held)),
            m_under(m_held == nullptr ? *under : *m_held),
            m_footings(std::move(footings)) {
    }

    void follow(const SoftMotion& soft) override {
        m_own->follow(soft);
        if (m_held != nullptr) {
            m_held->follow(soft);
        }
    }

    Vec3 place(std::size_t point) const override {
        const Vec3 place = m_own->place(point);
        const std::optional<Footing>& footing = m_footings[point];
        if (!footing.has_value()) {
            return place;
        }
        const auto at = [&](std::uint32_t other) { return m_under.place(other); };
        const Vec3 out = facing(*footing, at);
        return place + out * std::clamp(OVER_CLOTH - dot(place - at(footing->m_point), out), 0.0f, MOST_PUSH);
    }

    /// Which way the other cloth faces under a point when `at(point)` is where each of its points is.
    template <typename At>
    [[nodiscard]] static Vec3 facing(const Footing& footing, const At& at) {
        const Vec3 middle = at(footing.m_point);
        Vec3 out;
        for (const auto& [from, to] : footing.m_edges) {
            out = out + cross(at(from) - middle, at(to) - middle);
        }
        return unit(out, {});
    }

private:
    std::unique_ptr<PointMotionInterface> m_own;
    /// The other cloth, when only its influences move it.
    std::unique_ptr<PointMotionInterface> m_held;
    const PointMotionInterface& m_under;
    std::vector<std::optional<Footing>> m_footings;
};

/// For each point of `mesh`, the ends of the edges across from it in the triangles around it, in the order of their
/// corners.
std::vector<LyingPoints::Edges> edgesAround(const Export::Mesh& mesh) {
    std::vector<LyingPoints::Edges> edges(mesh.m_points.size());
    for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 3) {
        for (std::size_t first = 0; first < 3; ++first) {
            const auto at = [&](std::size_t next) {
                return mesh.m_vertices[mesh.m_triangles[corner + (first + next) % 3]].m_point;
            };
            edges[at(0)].push_back({at(1), at(2)});
        }
    }
    return edges;
}

/// Whether triangles are all around a point that has `edges` across from it.
bool isInside(const LyingPoints::Edges& edges) {
    return std::ranges::all_of(edges, [&](const std::array<std::uint32_t, 2>& edge) {
        return std::ranges::any_of(edges, [&](const std::array<std::uint32_t, 2>& next) { return next[0] == edge[1]; });
    });
}

/// Hair that swings with guides and lies on the shoulders.
class HairPoints final : public PointMotionInterface {
public:
    struct Point {
        Vec3 m_rest{};
        GuideHold m_hold{};
        /// How far down the strand it is past the place from which on the strand follows its guides.
        float m_down = 0.0f;
        /// How high the strand lies among the others.
        float m_layer = 0.0f;
    };

    explicit HairPoints(std::vector<Point> points) : m_points(std::move(points)) {
    }

    void follow(const SoftMotion& soft) override {
        m_soft = &soft;
        m_heights = soft.hair()->heightsOver(soft.shoulders(), SoftMotion::OFF_THE_SHOULDERS);
    }

    Vec3 place(std::size_t point) const override {
        const Point& hair = m_points[point];
        const Vec4 first = swung(hair.m_hold.m_guides[0], hair.m_down * hair.m_hold.m_reaches[0]);
        const Vec4 second = swung(hair.m_hold.m_guides[1], hair.m_down * hair.m_hold.m_reaches[1]);
        const Vec4 swing = second + (first - second) * hair.m_hold.m_share;
        const Vec3 place = transformPoint(m_soft->moved()[m_soft->joints().m_head], hair.m_rest) + swing.xyz();
        const ShoulderMap& shoulders = m_soft->shoulders();
        const Vec3 from = place - shoulders.centre();
        const float away = std::max(length(from), 1.0e-4f);
        const Vec3 way = from * (1.0f / away);
        if (way.y < ShoulderMap::LOWEST_RISE) {
            return place;
        }
        const float reach = shoulders.reach(way);
        const float lying = LYING_DEPTH * hair.m_layer;
        const float under = reach + SoftMotion::OFF_THE_SHOULDERS + lying - away;
        const float fades = std::clamp((under - DEEP) / (DEEPEST - DEEP), 0.0f, 1.0f);
        const float inside = std::max(under * (1.0f - fades * fades * (3.0f - 2.0f * fades)), 0.0f);
        const float over = std::max(away - reach - swing.w - lying, 0.0f) * PRESSED;
        return place + way * (inside - over);
    }

private:
    /// How far the guide `guide` has swung `along` of the way down, and how far off the shoulders hair may stand there.
    [[nodiscard]] Vec4 swung(std::size_t guide, float along) const {
        const HairMotion& motion = *m_soft->hair();
        const std::size_t nodes = motion.nodesPerGuide();
        const float at = std::clamp(along, 0.0f, 1.0f) * static_cast<float>(nodes - 1);
        const std::size_t before = std::min(static_cast<std::size_t>(at), nodes - 2) + guide * nodes;
        const float past = at - static_cast<float>(before - guide * nodes);
        const Vec4 from = Vec4::fromVec3(motion.swung(before), m_heights[before]);
        const Vec4 to = Vec4::fromVec3(motion.swung(before + 1), m_heights[before + 1]);
        return from + (to - from) * past;
    }

    std::vector<Point> m_points;
    const SoftMotion* m_soft = nullptr;
    std::vector<float> m_heights;
};

}  // namespace

Export::Influences exported(const JointInfluences& influences) {
    Export::Influences shares;
    for (std::size_t slot = 0; slot < JointInfluences::COUNT; ++slot) {
        shares.m_joints[slot] = influences.m_joints[slot];
        shares.m_weights[slot] = static_cast<float>(influences.m_weights[slot]) / 255.0f;
    }
    return Export::ordered(shares);
}

std::vector<std::uint32_t> keptPoints(const ShownSurface& shown) {
    const RefinedSurface& surface = *shown.m_surface;
    std::vector<bool> isKept(surface.surfaceSize());
    for (std::size_t corner = 0; corner < surface.corners().size(); corner += 3) {
        const std::span<const std::uint32_t> triangle = surface.corners().subspan(corner, 3);
        const bool isLeftOut =
            shown.m_isLeftOut != nullptr && !shown.m_isLeftOut->empty() &&
            std::ranges::all_of(triangle, [&](std::uint32_t point) { return (*shown.m_isLeftOut)[point]; });
        if (!isLeftOut) {
            std::ranges::for_each(triangle, [&](std::uint32_t point) { isKept[point] = true; });
        }
    }
    std::vector<std::uint32_t> kept;
    for (std::uint32_t point = 0; point < isKept.size(); ++point) {
        if (isKept[point]) {
            kept.push_back(point);
        }
    }
    return kept;
}

Export::Mesh meshOf(const ShownSurface& shown) {
    const RefinedSurface& surface = *shown.m_surface;
    const SurfaceShape& shape = *shown.m_shape;
    const std::vector<std::uint32_t> kept = keptPoints(shown);
    std::vector<std::uint32_t> places(surface.surfaceSize(), UNUSED);
    Export::Mesh mesh;
    for (const std::uint32_t point : kept) {
        places[point] = static_cast<std::uint32_t>(mesh.m_points.size());
        const Vec3 normal = shape.m_normals[point];
        const float inwards = shown.m_inwards.empty() ? 0.0f : shown.m_inwards[point];
        mesh.m_points.push_back(shape.m_positions[point] - normal * inwards);
        mesh.m_normals.push_back(normal);
        mesh.m_influences.push_back(exported(surface.influences()[point]));
    }
    const std::vector<Vec4> tangents = surface.tangents(shape);
    const std::span<const Vec2> uvs = surface.uvs(shape);
    std::vector<std::uint32_t> vertices(surface.sources().size(), UNUSED);
    for (std::size_t corner = 0; corner < surface.corners().size(); corner += 3) {
        const std::span<const std::uint32_t> points = surface.corners().subspan(corner, 3);
        const bool isLeftOut =
            shown.m_isLeftOut != nullptr && !shown.m_isLeftOut->empty() &&
            std::ranges::all_of(points, [&](std::uint32_t point) { return (*shown.m_isLeftOut)[point]; });
        for (std::size_t place = corner; place < corner + 3 && !isLeftOut; ++place) {
            const std::uint32_t drawn = surface.triangles()[place];
            if (vertices[drawn] == UNUSED) {
                vertices[drawn] = static_cast<std::uint32_t>(mesh.m_vertices.size());
                const Vec4& tangent = tangents[drawn];
                mesh.m_vertices.push_back(
                    {.m_point = places[surface.sources()[drawn]],
                     .m_uv = uvs[drawn],
                     .m_tangent = Vec4::fromVec3(tangent.xyz(), -tangent.w)});
            }
            mesh.m_triangles.push_back(vertices[drawn]);
        }
    }
    return mesh;
}

MovingPart skinPart(const ShownSurface& shown, const MuscledSkin& skin, std::size_t bones) {
    MovingPart part{.m_mesh = meshOf(shown)};
    const std::vector<std::uint32_t> kept = keptPoints(shown);
    std::vector<SkinPoints::Point> points;
    std::vector<std::vector<std::uint32_t>> followers(skin.m_names.size());
    std::vector<float> most(skin.m_names.size());
    for (const std::uint32_t point : kept) {
        most[skin.m_muscles[point]] = std::max(most[skin.m_muscles[point]], skin.m_follows[point][0]);
    }
    for (std::uint32_t place = 0; place < kept.size(); ++place) {
        const std::uint32_t point = kept[place];
        const std::uint8_t muscle = skin.m_muscles[point];
        const float follow = skin.m_follows[point][0];
        points.push_back(
            {.m_rest = part.m_mesh.m_points[place],
             .m_normal = part.m_mesh.m_normals[place],
             .m_influences = shown.m_surface->influences()[point],
             .m_muscle = muscle,
             .m_follow = follow,
             .m_along = skin.m_follows[point][1]});
        if (follow > LEAST_FOLLOW && follow >= most[muscle] * FIRMLY) {
            followers[muscle].push_back(place);
        }
    }
    for (std::size_t muscle = 0; muscle < followers.size(); ++muscle) {
        if (!followers[muscle].empty()) {
            const std::size_t parent = carrierOf(part.m_mesh, followers[muscle], bones);
            part.m_groups.push_back(
                {.m_name = "muscle_" + skin.m_names[muscle],
                 .m_kind = Export::JointKind::MUSCLE,
                 .m_parent = parent,
                 .m_points = std::move(followers[muscle])});
        }
    }
    if (!part.m_groups.empty()) {
        part.m_motion = std::make_unique<SkinPoints>(std::move(points));
    }
    return part;
}

MovingPart clothPart(
    const ShownSurface& shown,
    const Garment& garment,
    std::size_t slot,
    std::span<const float> gaps,
    std::size_t bones,
    std::size_t most) {
    MovingPart part{.m_mesh = meshOf(shown)};
    if (garment.nodes() == nullptr) {
        return part;
    }
    std::vector<ClothPoints::Point> points;
    std::vector<bool> swings;
    for (const std::uint32_t point : keptPoints(shown)) {
        const NodeInfluences& nodes = garment.nodeInfluences()[point];
        points.push_back(
            {.m_rest = part.m_mesh.m_points[points.size()],
             .m_influences = garment.surface().influences()[point],
             .m_skin = garment.skinUnder()[point],
             .m_nodes = nodes,
             .m_gap = gaps[point]});
        float swing = 0.0f;
        for (std::size_t held = 0; held < nodes.m_nodes.size(); ++held) {
            if (nodes.m_weights[held] > 0) {
                swing = std::max(swing, garment.nodes()->m_nodes[nodes.m_nodes[held]].m_swing);
            }
        }
        swings.push_back(swing > 0.0f);
    }
    part.m_groups = groupsOf(
        part.m_mesh,
        "cloth" + std::to_string(slot + 1) + "_",
        Export::JointKind::CLOTH,
        bones,
        most,
        [&](std::uint32_t point) { return swings[point]; });
    part.m_motion = std::make_unique<ClothPoints>(std::move(points), slot);
    return part;
}

void layOver(MovingPart& upper, const MovingPart& under) {
    ClothLayers layers;
    layers.add({.m_positions = under.m_mesh.m_points, .m_normals = under.m_mesh.m_normals});
    const std::vector<LyingPoints::Edges> edges = edgesAround(under.m_mesh);
    std::vector<std::optional<LyingPoints::Footing>> footings(upper.m_mesh.m_points.size());
    for (std::size_t point = 0; point < footings.size(); ++point) {
        const Vec3 rest = upper.m_mesh.m_points[point];
        const std::optional<std::size_t> nearest = layers.footing(rest, upper.m_mesh.m_normals[point]).m_point;
        if (!nearest.has_value() || !isInside(edges[*nearest])) {
            continue;
        }
        LyingPoints::Footing footing{.m_point = static_cast<std::uint32_t>(*nearest), .m_edges = edges[*nearest]};
        const Vec3 way = rest - under.m_mesh.m_points[*nearest];
        const Vec3 out =
            LyingPoints::facing(footing, [&](std::uint32_t other) { return under.m_mesh.m_points[other]; });
        const float height = dot(way, out);
        if (height > 0.0f && length(way - out * height) < BESIDE) {
            upper.m_mesh.m_points[point] = rest + out * std::max(OVER_CLOTH - height, 0.0f);
            footings[point] = std::move(footing);
        }
    }
    const auto held = [](const MovingPart& part) {
        return part.m_motion == nullptr ? std::make_unique<HeldPoints>(part.m_mesh.m_points, part.m_mesh.m_influences)
                                        : nullptr;
    };
    std::unique_ptr<PointMotionInterface> own = held(upper);
    if (own == nullptr) {
        own = std::move(upper.m_motion);
    }
    upper.m_motion =
        std::make_unique<LyingPoints>(std::move(own), under.m_motion.get(), held(under), std::move(footings));
}

MovingPart hairPart(
    Export::Mesh mesh,
    std::span<const StrandPlace> places,
    std::span<const GuideHold> holds,
    std::size_t head,
    std::size_t most) {
    MovingPart part{.m_mesh = std::move(mesh)};
    Export::Influences held;
    held.m_joints[0] = static_cast<std::uint16_t>(head);
    held.m_weights[0] = 1.0f;
    part.m_mesh.m_influences.assign(part.m_mesh.m_points.size(), held);
    if (holds.empty()) {
        return part;
    }
    std::vector<HairPoints::Point> points;
    for (std::size_t point = 0; point < places.size(); ++point) {
        const GuideHold& hold = holds[places[point].m_strand];
        points.push_back(
            {.m_rest = part.m_mesh.m_points[point],
             .m_hold = hold,
             .m_down = std::max(places[point].m_along - hold.m_from, 0.0f),
             .m_layer = scatter(places[point].m_strand, 33)});
    }
    part.m_groups = groupsOf(part.m_mesh, "hair_", Export::JointKind::HAIR, head + 1, most, [&](std::uint32_t point) {
        return points[point].m_down > LEAST_FOLLOW;
    });
    part.m_motion = std::make_unique<HairPoints>(std::move(points));
    return part;
}

}  // namespace MakersDozen::Creator
