#include "MakersDozen/Creator/MovingPart.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <utility>

#include "Easing.h"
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
constexpr float TAKEN_BELOW = 0.26f;
constexpr float TAKEN_OVER = 0.16f;
constexpr float TAKEN_BESIDE = 0.05f;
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
/// How far inside of the cloth under it cloth may start out to be laid over it, in metres.
constexpr float MOST_INSIDE = 0.01f;
/// How far cloth is held down by the cloth over it at most, in metres.
constexpr float MOST_HELD = 0.05f;
/// How far beside a point of the cloth under it cloth may lie to stay outside of it, in metres.
constexpr float BESIDE = 0.025f;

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
        bool m_isHeld = false;
    };

    ClothPoints(std::vector<Point> points, std::size_t place) : m_points(std::move(points)), m_place(place) {
    }

    void follow(const SoftMotion& soft) override {
        m_soft = &soft;
        m_thighs = soft.thighs(m_place);
        m_taken = soft.takesAlong(m_place);
    }

    Vec3 place(std::size_t point) const override {
        const Point& cloth = m_points[point];
        const SoftMotion::Cloth& worn = m_soft->cloth(m_place);
        const std::span<const Transform> moved = m_soft->moved();
        const Vec3 held = carried(cloth.m_skin.m_influences, moved, cloth.m_rest);
        const float taken = cloth.m_nodes.m_isSleeve ? 0.0f : takenAlong(cloth.m_rest, worn);
        const float hanging = 1.0f - taken;
        Vec3 place = carried(cloth.m_influences, moved, cloth.m_rest) * hanging + held * taken;
        for (std::size_t slot = 0; slot < cloth.m_nodes.m_nodes.size(); ++slot) {
            if (cloth.m_nodes.m_weights[slot] > 0) {
                place = place + worn.m_motion.swung(cloth.m_nodes.m_nodes[slot]) *
                                    (static_cast<float>(cloth.m_nodes.m_weights[slot]) / 255.0f * hanging);
            }
        }
        const std::array<std::int8_t, 4>& from = cloth.m_skin.m_away;
        const Vec3 away = turned(
            cloth.m_skin.m_influences,
            moved,
            Vec3{static_cast<float>(from[0]), static_cast<float>(from[1]), static_cast<float>(from[2])} * LIMP);
        const float outwards = dot(place - held, away);
        place =
            place + away * (std::max(cloth.m_isHeld ? std::min(outwards, 0.0f) : outwards, -cloth.m_gap) - outwards);
        const Vec3 sideways = unit({cloth.m_rest.x, 0.0f, cloth.m_rest.z}, {0.0f, 0.0f, 1.0f});
        const Vec3 aside = unit(
            turned(cloth.m_influences, moved, sideways) * hanging +
                turned(cloth.m_skin.m_influences, moved, sideways) * taken,
            sideways);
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
    /// How much of the way the thighs bring cloth at `rest` from hanging to moving with the skin under it.
    [[nodiscard]] float takenAlong(const Vec3& rest, const SoftMotion::Cloth& worn) const {
        if (worn.m_thighs.empty()) {
            return 0.0f;
        }
        const float low = std::clamp((worn.m_thighs.front().m_from.y + TAKEN_BELOW - rest.y) / TAKEN_OVER, 0.0f, 1.0f);
        const float left = smoothstep(-TAKEN_BESIDE, TAKEN_BESIDE, rest.x);
        return (m_taken[0] * left + m_taken[1] * (1.0f - left)) * low;
    }

    std::vector<Point> m_points;
    std::size_t m_place;
    const SoftMotion* m_soft = nullptr;
    std::vector<ClothLimb> m_thighs;
    std::array<float, SoftMotion::THIGHS> m_taken{};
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

/// The ends of the edges across from a point in the triangles around it, in the order of their corners.
using Edges = std::vector<std::array<std::uint32_t, 2>>;

std::vector<Edges> edgesAround(const Export::Mesh& mesh) {
    std::vector<Edges> edges(mesh.m_points.size());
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

/// Which way cloth faces at `point`, with `edges` around it, when `at(other)` is where each of its points is.
template <typename At>
Vec3 facing(std::uint32_t point, const Edges& edges, const At& at) {
    const Vec3 middle = at(point);
    Vec3 out;
    for (const auto& [from, to] : edges) {
        out = out + cross(at(from) - middle, at(to) - middle);
    }
    return unit(out, {});
}

/// For each point of cloth, the point it is close to of other cloth, if any.
using Footings = std::vector<std::optional<std::uint32_t>>;

/// Cloth over other cloth, which it stays clear of as both swing.
class LyingPoints final : public PointMotionInterface {
public:
    /// `alone` is how the cloth moves without any other, and `edges` are those around its points. `under`, which has to
    /// follow on its own, moves the other cloth.
    LyingPoints(
        std::unique_ptr<PointMotionInterface> own,
        const PointMotionInterface& alone,
        std::vector<Edges> edges,
        const PointMotionInterface& under,
        Footings footings) :
            m_own(std::move(own)),
            m_alone(alone),
            m_edges(std::move(edges)),
            m_under(under),
            m_footings(std::move(footings)) {
    }

    void follow(const SoftMotion& soft) override {
        m_own->follow(soft);
    }

    Vec3 place(std::size_t point) const override {
        const Vec3 place = m_own->place(point);
        const std::optional<std::uint32_t>& footing = m_footings[point];
        if (!footing.has_value()) {
            return place;
        }
        const Vec3 out = facing(static_cast<std::uint32_t>(point), m_edges[point], [&](std::uint32_t other) {
            return m_alone.place(other);
        });
        return place + out * std::clamp(OVER_CLOTH - dot(place - m_under.place(*footing), out), 0.0f, MOST_PUSH);
    }

private:
    std::unique_ptr<PointMotionInterface> m_own;
    const PointMotionInterface& m_alone;
    std::vector<Edges> m_edges;
    const PointMotionInterface& m_under;
    Footings m_footings;
};

/// Cloth under other cloth, which it does not leave as both swing.
class CoveredPoints final : public PointMotionInterface {
public:
    /// `over`, which has to follow on its own, is how the other cloth moves without any other, and `edges` are those
    /// around its points.
    CoveredPoints(
        std::unique_ptr<PointMotionInterface> own,
        const PointMotionInterface& over,
        std::vector<Edges> edges,
        Footings footings) :
            m_own(std::move(own)), m_over(over), m_edges(std::move(edges)), m_footings(std::move(footings)) {
    }

    void follow(const SoftMotion& soft) override {
        m_own->follow(soft);
    }

    Vec3 place(std::size_t point) const override {
        const Vec3 place = m_own->place(point);
        const std::optional<std::uint32_t>& footing = m_footings[point];
        if (!footing.has_value()) {
            return place;
        }
        const Vec3 out = facing(*footing, m_edges[*footing], [&](std::uint32_t other) { return m_over.place(other); });
        const float height = dot(place - m_over.place(*footing), out);
        return place - out * std::clamp(height + OVER_CLOTH - MOST_PUSH, 0.0f, MOST_HELD);
    }

private:
    std::unique_ptr<PointMotionInterface> m_own;
    const PointMotionInterface& m_over;
    std::vector<Edges> m_edges;
    Footings m_footings;
};

/// What each point of `cloth` is close to of `other`, if anything, from `least` to `most` metres outside of it.
/// `outAt(point, near)` is which way counts as outside for the point of `cloth` that is `near` one of `other`.
template <typename OutAt>
Footings footingsOf(const Export::Mesh& cloth, const Export::Mesh& other, float least, float most, const OutAt& outAt) {
    ClothLayers layers;
    layers.add({.m_positions = other.m_points, .m_normals = other.m_normals});
    Footings footings(cloth.m_points.size());
    for (std::uint32_t point = 0; point < footings.size(); ++point) {
        const Vec3& rest = cloth.m_points[point];
        const std::optional<std::size_t> nearest = layers.footing(rest, cloth.m_normals[point]).m_point;
        if (!nearest.has_value()) {
            continue;
        }
        const auto near = static_cast<std::uint32_t>(*nearest);
        const Vec3 way = rest - other.m_points[near];
        const Vec3 out = outAt(point, near);
        const float height = dot(way, out);
        if (height > least && height < most && length(way - out * height) < BESIDE) {
            footings[point] = near;
        }
    }
    return footings;
}

/// What each point of `upper` lies over of `under`, if anything. `outs` is which way each point of `upper` faces.
Footings groundOf(const Export::Mesh& upper, const Export::Mesh& under, std::span<const Vec3> outs) {
    return footingsOf(
        upper, under, -MOST_INSIDE, ClothLayers::NEAR, [&](std::uint32_t point, std::uint32_t) { return outs[point]; });
}

/// What lies over each point of `under` of `upper`, if anything. `outs` is which way each point of `upper` faces.
Footings coverOf(const Export::Mesh& under, const Export::Mesh& upper, std::span<const Vec3> outs) {
    return footingsOf(
        under, upper, -ClothLayers::NEAR, MOST_INSIDE, [&](std::uint32_t, std::uint32_t near) { return outs[near]; });
}

/// Works out each place only once until it follows again.
class RememberedPoints final : public PointMotionInterface {
public:
    RememberedPoints(std::unique_ptr<PointMotionInterface> own, std::size_t points) :
            m_own(std::move(own)), m_places(points) {
    }

    void follow(const SoftMotion& soft) override {
        m_own->follow(soft);
        std::ranges::fill(m_places, std::nullopt);
    }

    Vec3 place(std::size_t point) const override {
        std::optional<Vec3>& place = m_places[point];
        if (!place.has_value()) {
            place = m_own->place(point);
        }
        return *place;
    }

private:
    std::unique_ptr<PointMotionInterface> m_own;
    mutable std::vector<std::optional<Vec3>> m_places;
};

/// Lets `part`, which has a motion, remember it.
void remember(MovingPart& part) {
    part.m_motion = std::make_unique<RememberedPoints>(std::move(part.m_motion), part.m_mesh.m_points.size());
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
        m_swings = soft.hair()->swings(soft.shoulders(), SoftMotion::OFF_THE_SHOULDERS);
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
        const std::size_t places = m_soft->hair()->swingsPerGuide();
        const float at = std::clamp(along, 0.0f, 1.0f) * static_cast<float>(places - 1);
        const std::size_t before = std::min(static_cast<std::size_t>(at), places - 2);
        const Vec4& from = m_swings[guide * places + before];
        return from + (m_swings[guide * places + before + 1] - from) * (at - static_cast<float>(before));
    }

    std::vector<Point> m_points;
    const SoftMotion* m_soft = nullptr;
    std::vector<Vec4> m_swings;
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
    std::size_t place,
    const FittedCloth& fitted,
    std::size_t bones,
    std::size_t most) {
    MovingPart part{.m_mesh = meshOf(shown), .m_liesOnOthers = !garment.isFootwear()};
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
             .m_gap = fitted.m_gaps[point],
             .m_isHeld = !fitted.m_isHeld.empty() && fitted.m_isHeld[point]});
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
        "cloth" + std::to_string(place + 1) + "_",
        Export::JointKind::CLOTH,
        bones,
        most,
        [&](std::uint32_t point) { return swings[point]; });
    part.m_motion = std::make_unique<ClothPoints>(std::move(points), place);
    return part;
}

void layInOrder(std::span<MovingPart> parts) {
    struct Layer {
        std::size_t m_part = 0;
        const PointMotionInterface* m_alone = nullptr;
        std::vector<Edges> m_edges{};
        std::vector<Vec3> m_outs{};
        /// What it lies over of each layer before it, and what lies over it of each layer after it.
        std::vector<Footings> m_grounds{};
        std::vector<Footings> m_covers{};
    };
    std::vector<Layer> layers;
    std::vector<MovingPart*> clothes;
    for (MovingPart& part : parts) {
        if (part.m_layer > 0 && part.m_liesOnOthers) {
            clothes.push_back(&part);
        }
    }
    std::ranges::stable_sort(clothes, {}, &MovingPart::m_layer);
    for (MovingPart* const part : clothes) {
        const Export::Mesh& mesh = part->m_mesh;
        if (part->m_motion == nullptr) {
            part->m_motion = std::make_unique<HeldPoints>(mesh.m_points, mesh.m_influences);
        }
        remember(*part);
        Layer layer{
            .m_part = static_cast<std::size_t>(part - parts.data()),
            .m_alone = part->m_motion.get(),
            .m_edges = edgesAround(mesh)};
        for (std::uint32_t point = 0; point < mesh.m_points.size(); ++point) {
            layer.m_outs.push_back(
                facing(point, layer.m_edges[point], [&](std::uint32_t other) { return mesh.m_points[other]; }));
        }
        layers.push_back(std::move(layer));
    }
    for (std::size_t upper = 0; upper < layers.size(); ++upper) {
        const Export::Mesh& over = parts[layers[upper].m_part].m_mesh;
        for (std::size_t lower = 0; lower < upper; ++lower) {
            const Export::Mesh& under = parts[layers[lower].m_part].m_mesh;
            layers[upper].m_grounds.push_back(groundOf(over, under, layers[upper].m_outs));
            layers[lower].m_covers.push_back(coverOf(under, over, layers[upper].m_outs));
        }
    }
    for (std::size_t place = 0; place < layers.size(); ++place) {
        Layer& layer = layers[place];
        MovingPart& part = parts[layer.m_part];
        for (std::size_t lower = place; lower-- > 0;) {
            const MovingPart& under = parts[layers[lower].m_part];
            Footings& footings = layer.m_grounds[lower];
            for (std::size_t point = 0; point < footings.size(); ++point) {
                if (footings[point].has_value()) {
                    const Vec3& out = layer.m_outs[point];
                    Vec3& rest = part.m_mesh.m_points[point];
                    const float height = dot(rest - under.m_mesh.m_points[*footings[point]], out);
                    rest = rest + out * std::max(OVER_CLOTH - height, 0.0f);
                }
            }
            part.m_motion = std::make_unique<LyingPoints>(
                std::move(part.m_motion), *layer.m_alone, layer.m_edges, *under.m_motion, std::move(footings));
            part.m_wornOver.push_back(layers[lower].m_part);
        }
        for (std::size_t upper = place + 1; upper < layers.size(); ++upper) {
            part.m_motion = std::make_unique<CoveredPoints>(
                std::move(part.m_motion),
                *layers[upper].m_alone,
                layers[upper].m_edges,
                std::move(layer.m_covers[upper - place - 1]));
            part.m_wornUnder.push_back(layers[upper].m_part);
        }
        remember(part);
    }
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
