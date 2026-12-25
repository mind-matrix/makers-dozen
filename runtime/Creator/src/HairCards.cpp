#include "MakersDozen/Creator/HairCards.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/RibbonJoints.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

/// The scalp of the template that grows hair, in square metres.
constexpr float SCALP = 0.055f;
/// How many times as wide as the way from one to the next locks are, and how wide they are at most, in metres.
constexpr float OVERLAPS = 2.3f;
constexpr float WIDEST_LOCK = 0.0085f;
constexpr float WIDEST_COIL = 0.0055f;
/// How far a straight piece of a lock may stray from the hair it stands for, and how long it is at most, in metres.
constexpr float LOCK_STRAY = 0.0012f;
constexpr float LONGEST_PIECE = 0.045f;
/// About how many triangles a lock has.
constexpr std::size_t TRIANGLES_IN_LOCK = 12;
/// By how much further apart locks are tried when there are too many triangles.
constexpr float FURTHER = 1.06f;
constexpr std::size_t HAIR_POINTS = 4;
/// How far a lock turns about itself at most, in radians.
constexpr float LOCK_ROLL = 0.55f;
/// How much of a lock's width is left at its root and its tip.
constexpr float LOCK_ROOT = 0.75f;
constexpr float LOCK_TIP = 0.55f;
constexpr float HAIR_TIP = 0.12f;
/// How many times wider than its hair a ribbon is, as thinner ones are lost between the pixels of a picture.
constexpr float STOUT = 1.7f;
constexpr float MOST_STOUT = 4.0f;
/// The texture's columns: first locks, each different, then a narrow one for each other ink.
constexpr std::uint32_t LOCKS = 6;
constexpr float LOCK_COLUMN = 0.125f;
constexpr float HAIR_COLUMN = 0.0625f;
/// What a ribbon leaves out at either side of its column, as a share of it.
constexpr float COLUMN_MARGIN = 0.06f;
constexpr std::uint32_t HAIRS_IN_LOCK = 22;
/// The width of a painted hair and how far it sways, as shares of its column.
constexpr float PAINTED_WIDTH = 0.052f;
constexpr float PAINTED_SWAY = 0.05f;
/// How much darker hair is where it leaves the skin, where other hair keeps the light off it.
constexpr float ROOT_DARKNESS = 0.45f;
constexpr float DARK_FOR = 0.3f;

/// `direction` of length 1, or `other` when it has none.
Vec3 unit(const Vec3& direction, const Vec3& other) {
    const float size = length(direction);
    return size > 1.0e-6f ? direction * (1.0f / size) : other;
}

/// The left edge of the column a strand of `ink` shows, and the column's width.
Vec2 columnOf(HairInk ink, std::uint32_t strand) {
    if (ink == HairInk::LOCK) {
        const auto lock = std::min(static_cast<std::uint32_t>(scatter(strand, 42) * LOCKS), LOCKS - 1);
        return {static_cast<float>(lock) * LOCK_COLUMN, LOCK_COLUMN};
    }
    const float past = static_cast<float>(static_cast<std::uint32_t>(ink) - static_cast<std::uint32_t>(HairInk::BROW));
    return {static_cast<float>(LOCKS) * LOCK_COLUMN + past * HAIR_COLUMN, HAIR_COLUMN};
}

/// The place `along` of the way from the first to the last of `points`.
Vec3 placeOn(std::span<const Vec3> points, float along) {
    return onCurve(points, along * static_cast<float>(points.size() - 1));
}

/// How far `point` is from the straight line between `from` and `to`.
float strayOf(const Vec3& point, const Vec3& from, const Vec3& to) {
    const Vec3 way = to - from;
    const float share = std::clamp(dot(point - from, way) / std::max(dot(way, way), 1.0e-12f), 0.0f, 1.0f);
    return length(point - from - way * share);
}

/// Where along `strand` the straight pieces of a ribbon have to meet for none to stray from it by more than `stray` or
/// to be longer than `longest`.
std::vector<float> bendsOf(std::span<const Vec3> strand, float stray, float longest) {
    const std::size_t steps = (strand.size() - 1) * 2;
    std::vector<Vec3> places;
    for (std::size_t step = 0; step <= steps; ++step) {
        places.push_back(placeOn(strand, static_cast<float>(step) / static_cast<float>(steps)));
    }
    std::vector<bool> isBend(places.size(), false);
    isBend.front() = true;
    isBend.back() = true;
    std::vector<std::pair<std::size_t, std::size_t>> pieces{{0, steps}};
    while (!pieces.empty()) {
        const auto [from, to] = pieces.back();
        pieces.pop_back();
        std::size_t furthest = (from + to) / 2;
        float most = 0.0f;
        for (std::size_t at = from + 1; at < to; ++at) {
            const float strays = strayOf(places[at], places[from], places[to]);
            furthest = strays > most ? at : furthest;
            most = std::max(most, strays);
        }
        if (to - from > 1 && (most > stray || length(places[to] - places[from]) > longest)) {
            isBend[furthest] = true;
            pieces.emplace_back(from, furthest);
            pieces.emplace_back(furthest, to);
        }
    }
    std::vector<float> bends;
    for (std::size_t step = 0; step <= steps; ++step) {
        if (isBend[step]) {
            bends.push_back(static_cast<float>(step) / static_cast<float>(steps));
        }
    }
    return bends;
}

/// `count` places at even distances from the root to the tip.
std::vector<float> evenly(std::size_t count) {
    std::vector<float> places;
    for (std::size_t at = 0; at < count; ++at) {
        places.push_back(static_cast<float>(at) / static_cast<float>(count - 1));
    }
    return places;
}

/// How a strand is made a ribbon.
struct Ribbon {
    std::uint32_t m_strand = 0;
    /// The places along the strand where it has points.
    std::vector<float> m_bends{};
    HairInk m_ink = HairInk::LOCK;
    float m_width = 0.0f;
    float m_root = 1.0f;
    float m_tip = 1.0f;
    float m_roll = 0.0f;
};

/// Adds the line `strand` as `ribbon` to `hair`. `outwards` tells which way a place on it faces.
template <typename Outwards>
void addRibbon(HairMesh& hair, std::span<const Vec3> strand, const Ribbon& ribbon, const Outwards& outwards) {
    Export::Mesh& mesh = hair.m_mesh;
    const auto first = static_cast<std::uint32_t>(mesh.m_points.size());
    const Vec2 column = columnOf(ribbon.m_ink, ribbon.m_strand);
    const float margin = column.y * COLUMN_MARGIN;
    const float step = 0.5f / static_cast<float>(strand.size() - 1);
    Vec3 across{1.0f, 0.0f, 0.0f};
    for (std::size_t at = 0; at < ribbon.m_bends.size(); ++at) {
        const float along = ribbon.m_bends[at];
        const Vec3 centre = placeOn(strand, along);
        const Vec3 way = unit(
            placeOn(strand, std::min(along + step, 1.0f)) - placeOn(strand, std::max(along - step, 0.0f)),
            {0.0f, -1.0f, 0.0f});
        const Vec3 outward = outwards(centre);
        const Vec3 level = unit(cross(way, outward), across);
        const Vec3 rolled = rotate(Quat::fromAxisAngle(way, ribbon.m_roll), level);
        across = at > 0 && dot(rolled, across) < 0.0f ? rolled * -1.0f : rolled;
        const float swell = ribbon.m_root + (1.0f - ribbon.m_root) * std::min(along * 4.0f, 1.0f);
        const float narrows = 1.0f + (ribbon.m_tip - 1.0f) * smoothstep(0.35f, 1.0f, along);
        const float half = 0.5f * ribbon.m_width * swell * narrows;
        for (const float side : {-1.0f, 1.0f}) {
            const auto point = static_cast<std::uint32_t>(mesh.m_points.size());
            mesh.m_points.push_back(centre + across * (half * side));
            mesh.m_normals.push_back(unit(outward - way * (dot(outward, way) * 0.7f), outward));
            mesh.m_vertices.push_back(
                {.m_point = point,
                 .m_uv = {column.x + (side < 0.0f ? margin : column.y - margin), 0.002f + 0.996f * along},
                 .m_tangent = Vec4::fromVec3(across, -1.0f)});
            hair.m_places.push_back({.m_strand = ribbon.m_strand, .m_along = along});
        }
        if (at > 0) {
            const std::uint32_t next = first + static_cast<std::uint32_t>(at) * 2;
            mesh.m_triangles.insert(mesh.m_triangles.end(), {next - 2, next - 1, next, next - 1, next + 1, next});
        }
    }
}

/// One of `strands` for each cube of `side` metres that has any roots.
std::vector<std::uint32_t> oneInEach(const Strands& strands, float side) {
    std::set<std::tuple<int, int, int>> taken;
    std::vector<std::uint32_t> chosen;
    for (std::uint32_t index = 0; index < strands.count(); ++index) {
        const Vec3 root = strands.strand(index)[0] * (1.0f / side);
        const std::tuple cube{
            static_cast<int>(std::floor(root.x)),
            static_cast<int>(std::floor(root.y)),
            static_cast<int>(std::floor(root.z))};
        if (taken.insert(cube).second) {
            chosen.push_back(index);
        }
    }
    return chosen;
}

/// A picture that hair is painted into.
class HairCanvas final {
public:
    explicit HairCanvas(std::uint32_t side) :
            m_side(side), m_colours(std::size_t{side} * side), m_covers(m_colours.size()) {
    }

    /// Fills the columns from `left` to `right`, as shares of the picture, with what `ink` tells for each place across
    /// and down them, from 0 to 1: a colour, and how much of the place it covers.
    template <typename Ink>
    void fill(float left, float right, const Ink& ink) {
        const auto from = static_cast<std::uint32_t>(std::lround(left * static_cast<float>(m_side)));
        const auto to = static_cast<std::uint32_t>(std::lround(right * static_cast<float>(m_side)));
        for (std::uint32_t row = 0; row < m_side; ++row) {
            for (std::uint32_t column = from; column < to; ++column) {
                const Vec4 painted =
                    ink((static_cast<float>(column - from) + 0.5f) / static_cast<float>(to - from),
                        (static_cast<float>(row) + 0.5f) / static_cast<float>(m_side));
                const std::size_t texel = std::size_t{row} * m_side + column;
                m_colours[texel] = painted.xyz();
                m_covers[texel] = painted.w;
            }
        }
    }

    [[nodiscard]] ColourImage picture() const {
        ColourImage image{.m_width = m_side, .m_height = m_side};
        image.m_texels.reserve(m_colours.size() * 4);
        const auto encoded = [](float light) {
            const float clear = std::clamp(light, 0.0f, 1.0f);
            const float value = clear <= 0.0031308f ? clear * 12.92f : 1.055f * std::pow(clear, 1.0f / 2.4f) - 0.055f;
            return static_cast<std::uint8_t>(std::lround(value * 255.0f));
        };
        for (std::size_t texel = 0; texel < m_colours.size(); ++texel) {
            const Vec3& colour = m_colours[texel];
            image.m_texels.insert(
                image.m_texels.end(),
                {encoded(colour.x),
                 encoded(colour.y),
                 encoded(colour.z),
                 static_cast<std::uint8_t>(std::lround(std::clamp(m_covers[texel], 0.0f, 1.0f) * 255.0f))});
        }
        return image;
    }

private:
    std::uint32_t m_side;
    std::vector<Vec3> m_colours;
    std::vector<float> m_covers;
};

Vec3 blend(const Vec3& from, const Vec3& to, float share) {
    return from + (to - from) * share;
}

/// A hair painted in a lock.
struct PaintedHair {
    float m_across = 0.0f;
    float m_width = 0.0f;
    float m_end = 1.0f;
    float m_phase = 0.0f;
    float m_light = 1.0f;
    bool m_isGrey = false;
};

/// The hairs of the lock `lock`, the topmost last.
std::array<PaintedHair, HAIRS_IN_LOCK> hairsOf(std::uint32_t lock, float greying) {
    std::array<PaintedHair, HAIRS_IN_LOCK> hairs;
    for (std::uint32_t index = 0; index < HAIRS_IN_LOCK; ++index) {
        const std::uint32_t seed = lock * HAIRS_IN_LOCK + index;
        const float place = (static_cast<float>(index * 7 % HAIRS_IN_LOCK) + 0.5f) / static_cast<float>(HAIRS_IN_LOCK);
        const float stray = scatter(seed, 53);
        hairs[index] = {
            .m_across = 0.5f + (place - 0.5f) * (0.42f + 0.44f * scatter(seed, 51)),
            .m_width = PAINTED_WIDTH * (0.7f + 0.6f * scatter(seed, 52)),
            .m_end = 1.0f - 0.45f * stray * stray,
            .m_phase = scatter(seed, 54) * 2.0f * std::numbers::pi_v<float>,
            .m_light = 0.72f + 0.5f * scatter(seed, 55),
            .m_isGrey = scatter(seed, 56) < greying};
    }
    return hairs;
}

}  // namespace

HairMesh hairLocks(const Strands& strands, const Vec3& middle, float scale, bool coils, std::size_t most) {
    HairMesh hair;
    if (strands.count() == 0) {
        return hair;
    }
    std::vector<std::uint32_t> chosen;
    std::vector<std::vector<float>> bends(strands.count());
    float apart = scale * std::sqrt(SCALP * TRIANGLES_IN_LOCK / static_cast<float>(most)) / FURTHER;
    for (std::size_t triangles = most + 1; triangles > most;) {
        apart *= FURTHER;
        chosen = oneInEach(strands, apart);
        triangles = 0;
        for (const std::uint32_t strand : chosen) {
            if (bends[strand].empty()) {
                bends[strand] = bendsOf(strands.strand(strand), scale * LOCK_STRAY, scale * LONGEST_PIECE);
            }
            triangles += 2 * (bends[strand].size() - 1);
        }
    }
    const float width = std::min(apart * OVERLAPS, scale * (coils ? WIDEST_COIL : WIDEST_LOCK));
    for (const std::uint32_t strand : chosen) {
        addRibbon(
            hair,
            strands.strand(strand),
            {.m_strand = strand,
             .m_bends = std::move(bends[strand]),
             .m_ink = HairInk::LOCK,
             .m_width = width * (0.8f + 0.4f * scatter(strand, 43)),
             .m_root = LOCK_ROOT,
             .m_tip = LOCK_TIP,
             .m_roll = LOCK_ROLL * scatterAround(strand, 44)},
            [&](const Vec3& place) {
                return unit(place - Vec3{middle.x, std::min(middle.y, place.y), middle.z}, {0.0f, 1.0f, 0.0f});
            });
    }
    return hair;
}

HairMesh singleHairs(const Strands& strands, std::span<const HairRoot> roots, HairInk ink, std::size_t most) {
    HairMesh hair;
    const std::size_t count = std::min(strands.count(), most);
    const float each = static_cast<float>(strands.count()) / static_cast<float>(std::max<std::size_t>(count, 1));
    for (std::size_t place = 0; place < count; ++place) {
        const auto strand = static_cast<std::uint32_t>(static_cast<float>(place) * each);
        const std::span<const Vec3> line = strands.strand(strand);
        addRibbon(
            hair,
            line,
            {.m_strand = strand,
             .m_bends = evenly(std::clamp(line.size(), std::size_t{2}, HAIR_POINTS)),
             .m_ink = ink,
             .m_width = strands.m_width * std::min(STOUT * std::sqrt(each), MOST_STOUT),
             .m_root = 0.9f,
             .m_tip = HAIR_TIP},
            [&](const Vec3&) { return roots[strands.m_roots[strand]].m_normal; });
    }
    return hair;
}

ColourImage hairPicture(const HairInks& inks, std::uint32_t side) {
    HairCanvas canvas(side);
    for (std::uint32_t lock = 0; lock < LOCKS; ++lock) {
        const std::array<PaintedHair, HAIRS_IN_LOCK> hairs = hairsOf(lock, inks.m_greying);
        const Vec3 around = blend(blend(inks.m_root, inks.m_tip, 0.5f), inks.m_grey, inks.m_greying);
        const float left = columnOf(HairInk::LOCK, 0).y * static_cast<float>(lock);
        canvas.fill(left, left + LOCK_COLUMN, [&](float across, float along) {
            Vec4 painted = Vec4::fromVec3(around, 0.0f);
            const float dark = 1.0f - ROOT_DARKNESS * (1.0f - smoothstep(0.0f, DARK_FOR, along));
            for (const PaintedHair& one : hairs) {
                const float sways = std::sin(along * 7.0f + one.m_phase) + 0.4f * std::sin(along * 19.0f - one.m_phase);
                const float middle = one.m_across + PAINTED_SWAY * sways * along;
                const float thins = 1.0f - 0.75f * smoothstep(0.35f, 1.0f, along / one.m_end);
                const float half = 0.5f * one.m_width * thins;
                const float off = std::abs(across - middle) / half;
                const float cover = (1.0f - smoothstep(0.75f, 1.25f, off)) * (along < one.m_end ? 1.0f : 0.0f);
                if (cover > painted.w || cover > 0.6f) {
                    const Vec3 own = one.m_isGrey ? inks.m_grey : blend(inks.m_root, inks.m_tip, along);
                    const float round = 1.0f - 0.35f * std::min(off * off, 1.0f);
                    painted = Vec4::fromVec3(own * (one.m_light * round * dark), std::max(cover, painted.w));
                }
            }
            return painted;
        });
    }
    const std::array<Vec3, static_cast<std::size_t>(HairInk::COUNT)> singles{
        Vec3{}, inks.m_brow, inks.m_lash, inks.m_beard, inks.m_body};
    for (std::uint32_t ink = static_cast<std::uint32_t>(HairInk::BROW); ink < singles.size(); ++ink) {
        const Vec2 column = columnOf(static_cast<HairInk>(ink), 0);
        const float greys = ink == static_cast<std::uint32_t>(HairInk::LASH) ? 0.0f : inks.m_greying;
        const Vec3 colour = blend(singles[ink], inks.m_grey, greys);
        canvas.fill(column.x, column.x + column.y, [&](float, float) { return Vec4::fromVec3(colour, 1.0f); });
    }
    return canvas.picture();
}

}  // namespace MakersDozen::Creator
