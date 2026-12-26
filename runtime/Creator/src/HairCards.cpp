#include "MakersDozen/Creator/HairCards.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/RibbonJoints.h"
#include "MakersDozen/Export/JointFit.h"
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
/// The least width of a lock as a share of the way from one to the next, and how far it may stray when it is wide.
constexpr float LEAST_OVERLAP = 1.6f;
constexpr float STRAY_OF_WIDTH = 0.14f;
constexpr float PIECE_OF_WIDTH = 5.3f;
/// How many triangles a lock has at least.
constexpr std::size_t TRIANGLES_IN_LOCK = 4;
/// By how much further apart locks are tried when there are too many triangles.
constexpr float FURTHER = 1.06f;
constexpr std::size_t HAIR_POINTS = 4;
/// How far a lock turns about itself at most, in radians.
constexpr float LOCK_ROLL = 0.55f;
/// How much of a lock's width is left at its root and its tip.
constexpr float LOCK_ROOT = 0.75f;
constexpr float LOCK_TIP = 0.55f;
constexpr float HAIR_TIP = 0.12f;
/// How far a line may stray from the hair it stands for, in metres, and how much brighter or darker one is than
/// another.
constexpr float STRAND_STRAY = 0.0008f;
constexpr float STRAND_VARIETY = 0.3f;
/// How many times wider than its hair a ribbon is, as thinner ones are lost between the pixels of a picture.
constexpr float STOUT = 1.7f;
constexpr float MOST_STOUT = 4.0f;
/// How much the front of a ribbon counts for where it is lit from, against where hair around it faces.
constexpr float LIT_FROM_FRONT = 0.6f;
/// The texture's columns: first locks, each different, then a broad one, then a narrow one for each other ink.
constexpr std::uint32_t LOCKS = 4;
constexpr float LOCK_COLUMN = 0.125f;
constexpr float BROAD_COLUMN = 0.25f;
/// From what width on a lock shows the broad column, in metres.
constexpr float BROAD_FROM = 0.012f;
/// Over how many times its width a broad lock evens out the coils of the hair it stands for.
constexpr float COILS_IN_LOCK = 1.6f;
constexpr float HAIR_COLUMN = 0.0625f;
/// What a ribbon leaves out at either side of its column, as a share of it.
constexpr float COLUMN_MARGIN = 0.06f;
constexpr std::uint32_t HAIRS_IN_LOCK = 22;
constexpr std::uint32_t HAIRS_IN_BROAD = 52;
/// The width of a painted hair and how far it sways, as shares of a lock's column.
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
Vec2 columnOf(HairInk ink, std::uint32_t strand, bool isBroad = false) {
    constexpr float NARROW = static_cast<float>(LOCKS) * LOCK_COLUMN;
    if (ink == HairInk::LOCK && isBroad) {
        return {NARROW, BROAD_COLUMN};
    }
    if (ink == HairInk::LOCK) {
        const auto lock = std::min(static_cast<std::uint32_t>(scatter(strand, 42) * LOCKS), LOCKS - 1);
        return {static_cast<float>(lock) * LOCK_COLUMN, LOCK_COLUMN};
    }
    const float past = static_cast<float>(static_cast<std::uint32_t>(ink) - static_cast<std::uint32_t>(HairInk::BROW));
    return {NARROW + BROAD_COLUMN + past * HAIR_COLUMN, HAIR_COLUMN};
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

/// `strand` with each point in the middle of those less than half of `window` metres away along it, or less where one
/// of its ends is closer.
std::vector<Vec3> evenedOut(std::span<const Vec3> strand, float window) {
    float size = 0.0f;
    for (std::size_t point = 1; point < strand.size(); ++point) {
        size += length(strand[point] - strand[point - 1]);
    }
    const float points = window / std::max(size, 1.0e-6f) * static_cast<float>(strand.size() - 1);
    const auto reach = static_cast<std::size_t>(std::lround(0.5f * points));
    std::vector<Vec3> even;
    for (std::size_t point = 0; point < strand.size(); ++point) {
        const std::size_t around = std::min({reach, point, strand.size() - 1 - point});
        const std::span<const Vec3> near = strand.subspan(point - around, 2 * around + 1);
        even.push_back(std::accumulate(near.begin(), near.end(), Vec3{}) * (1.0f / static_cast<float>(near.size())));
    }
    return even;
}

/// `count` places at even distances from the root to the tip.
std::vector<float> evenly(std::size_t count) {
    std::vector<float> places;
    for (std::size_t at = 0; at < count; ++at) {
        places.push_back(static_cast<float>(at) / static_cast<float>(count - 1));
    }
    return places;
}

/// Which way a ribbon that runs along `way` is lit from where its front faces `front` and hair faces `outward`.
/// Programs turn it around where they show the back, so it is on the side of the front, and it lies across the ribbon,
/// so that one that stands upright is lit from the sides.
Vec3 normalOf(const Vec3& front, const Vec3& way, const Vec3& outward) {
    const Vec3 off = outward - way * dot(outward, way);
    return unit(off * (dot(off, front) < 0.0f ? -1.0f : 1.0f) + front * LIT_FROM_FRONT, front);
}

/// How a strand is made a ribbon.
struct Ribbon {
    std::uint32_t m_strand = 0;
    /// The places along the strand where it has points.
    std::vector<float> m_bends{};
    HairInk m_ink = HairInk::LOCK;
    bool m_isBroad = false;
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
    const Vec2 column = columnOf(ribbon.m_ink, ribbon.m_strand, ribbon.m_isBroad);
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
        const Vec3 normal = normalOf(cross(across, way), way, outward);
        for (const float side : {-1.0f, 1.0f}) {
            const auto point = static_cast<std::uint32_t>(mesh.m_points.size());
            mesh.m_points.push_back(centre + across * (half * side));
            mesh.m_normals.push_back(normal);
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

/// The places in the list from 0 on, `count` of them.
std::vector<std::uint32_t> firstPlaces(std::size_t count) {
    std::vector<std::uint32_t> places(count);
    std::iota(places.begin(), places.end(), 0u);
    return places;
}

/// One of the strands `among` those of `strands` for each cube of `side` metres that has any roots.
std::vector<std::uint32_t> oneInEach(const Strands& strands, std::span<const std::uint32_t> among, float side) {
    std::set<std::tuple<int, int, int>> taken;
    std::vector<std::uint32_t> chosen;
    for (const std::uint32_t index : among) {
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

Vec3 blend(const Vec3& from, const Vec3& to, float share) {
    return from + (to - from) * share;
}

/// `light` in sRGB.
std::uint8_t encoded(float light) {
    const float clear = std::clamp(light, 0.0f, 1.0f);
    const float value = clear <= 0.0031308f ? clear * 12.92f : 1.055f * std::pow(clear, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(value * 255.0f));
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

/// A hair painted in a lock.
struct PaintedHair {
    float m_across = 0.0f;
    float m_width = 0.0f;
    float m_sway = 0.0f;
    float m_end = 1.0f;
    float m_phase = 0.0f;
    float m_light = 1.0f;
    bool m_isGrey = false;
};

/// The `count` hairs of the lock `lock`, the topmost last, for a column `size` times as wide as a lock's.
std::vector<PaintedHair> hairsOf(std::uint32_t lock, std::uint32_t count, float size, float greying) {
    std::vector<PaintedHair> hairs(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const std::uint32_t seed = lock * HAIRS_IN_LOCK + index;
        const float place = (static_cast<float>(index * 7 % count) + 0.5f) / static_cast<float>(count);
        const float stray = scatter(seed, 53);
        hairs[index] = {
            .m_across = 0.5f + (place - 0.5f) * (0.42f + 0.44f * scatter(seed, 51)),
            .m_width = PAINTED_WIDTH / size * (0.7f + 0.6f * scatter(seed, 52)),
            .m_sway = PAINTED_SWAY / size,
            .m_end = 1.0f - 0.45f * stray * stray,
            .m_phase = scatter(seed, 54) * 2.0f * std::numbers::pi_v<float>,
            .m_light = 0.72f + 0.5f * scatter(seed, 55),
            .m_isGrey = scatter(seed, 56) < greying};
    }
    return hairs;
}

/// The colours of hair in linear light: where it leaves the skin, at its tip, and when it is grey.
struct StrandInk {
    Vec3 m_root{};
    Vec3 m_tip{};
    Vec3 m_grey{};
    float m_greying = 0.0f;
};

StrandInk inkOf(HairInk ink, const HairInks& inks) {
    const auto plain = [&](const Vec3& colour, float greying) {
        return StrandInk{.m_root = colour, .m_tip = colour, .m_grey = inks.m_grey, .m_greying = greying};
    };
    switch (ink) {
        case HairInk::BROW:
            return plain(inks.m_brow, inks.m_greying);
        case HairInk::LASH:
            return plain(inks.m_lash, 0.0f);
        case HairInk::BEARD:
            return plain(inks.m_beard, inks.m_greying);
        case HairInk::BODY:
            return plain(inks.m_body, inks.m_greying);
        case HairInk::LOCK:
        case HairInk::COUNT:
            break;
    }
    return {.m_root = inks.m_root, .m_tip = inks.m_tip, .m_grey = inks.m_grey, .m_greying = inks.m_greying};
}

/// The colour of the strand `strand` at `along` of its way.
std::array<std::uint8_t, 4> colourOf(const StrandInk& ink, std::uint32_t strand, float along) {
    const Vec3 own = scatter(strand, 56) < ink.m_greying ? ink.m_grey : blend(ink.m_root, ink.m_tip, along);
    const Vec3 colour = own * (1.0f + STRAND_VARIETY * scatterAround(strand, 55));
    return {encoded(colour.x), encoded(colour.y), encoded(colour.z), 255};
}

/// Adds the strand `strand` of `strands` to `hairs`, with points at `bends`. Its root is `width` metres wide.
void addStrand(
    HairStrands& hairs,
    const Strands& strands,
    std::uint32_t strand,
    std::span<const float> bends,
    float width,
    const StrandInk& ink) {
    Export::Strands& lines = hairs.m_strands;
    for (const float along : bends) {
        lines.m_points.push_back(placeOn(strands.strand(strand), along));
        lines.m_radii.push_back(0.5f * width * (1.0f + (HAIR_TIP - 1.0f) * smoothstep(0.35f, 1.0f, along)));
        lines.m_colours.push_back(colourOf(ink, strand, along));
        hairs.m_places.push_back({.m_strand = strand, .m_along = along});
    }
    lines.m_starts.push_back(static_cast<std::uint32_t>(lines.m_points.size()));
}

}  // namespace

HairMesh hairLocks(const HeadHair& head, std::size_t most) {
    const Strands& strands = head.m_strands;
    const float scale = head.m_scale;
    HairMesh hair;
    if (strands.count() == 0 || most == 0) {
        return hair;
    }
    const std::vector<std::uint32_t> all =
        head.m_among.empty() ? firstPlaces(strands.count()) : std::vector(head.m_among.begin(), head.m_among.end());
    std::vector<std::uint32_t> chosen;
    std::vector<std::vector<Vec3>> lines(strands.count());
    std::vector<std::vector<float>> bends(strands.count());
    float width = 0.0f;
    float bentBy = 0.0f;
    float apart = scale * std::sqrt(SCALP * TRIANGLES_IN_LOCK / static_cast<float>(most)) / FURTHER;
    for (std::size_t triangles = most + 1; triangles > most;) {
        apart *= FURTHER;
        width = std::max(
            std::min(apart * OVERLAPS, scale * (head.m_coils ? WIDEST_COIL : WIDEST_LOCK)), apart * LEAST_OVERLAP);
        const float stray = std::max(scale * LOCK_STRAY, width * STRAY_OF_WIDTH);
        if (std::exchange(bentBy, stray) != stray) {
            std::ranges::fill(bends, std::vector<float>{});
        }
        const float longest = std::max(scale * LONGEST_PIECE, width * PIECE_OF_WIDTH);
        chosen = oneInEach(strands, all, apart);
        triangles = 0;
        for (const std::uint32_t strand : chosen) {
            if (bends[strand].empty()) {
                const std::span<const Vec3> line = strands.strand(strand);
                lines[strand] = head.m_coils && width > scale * BROAD_FROM ? evenedOut(line, width * COILS_IN_LOCK)
                                                                           : std::vector(line.begin(), line.end());
                bends[strand] = bendsOf(lines[strand], stray, longest);
            }
            triangles += 2 * (bends[strand].size() - 1);
        }
    }
    for (const std::uint32_t strand : chosen) {
        addRibbon(
            hair,
            lines[strand],
            {.m_strand = strand,
             .m_bends = std::move(bends[strand]),
             .m_ink = HairInk::LOCK,
             .m_isBroad = width > scale * BROAD_FROM,
             .m_width = width * (0.8f + 0.4f * scatter(strand, 43)),
             .m_root = LOCK_ROOT,
             .m_tip = LOCK_TIP,
             .m_roll = LOCK_ROLL * scatterAround(strand, 44)},
            [&](const Vec3& place) {
                const Vec3& middle = head.m_middle;
                return unit(place - Vec3{middle.x, std::min(middle.y, place.y), middle.z}, {0.0f, 1.0f, 0.0f});
            });
    }
    return hair;
}

HairMesh
singleHairs(const Strands& strands, std::span<const HairRoot> roots, HairInk ink, const HairThinning& thinning) {
    HairMesh hair;
    const std::size_t count = std::min(strands.count(), thinning.m_most);
    const float each = static_cast<float>(strands.count()) / static_cast<float>(std::max<std::size_t>(count, 1));
    for (std::size_t place = 0; place < count; ++place) {
        const auto strand = static_cast<std::uint32_t>(static_cast<float>(place) * each);
        const std::span<const Vec3> line = strands.strand(strand);
        addRibbon(
            hair,
            line,
            {.m_strand = strand,
             .m_bends = evenly(std::clamp(line.size(), std::size_t{2}, thinning.m_points)),
             .m_ink = ink,
             .m_width = strands.m_width * std::min(STOUT * std::sqrt(each), MOST_STOUT) * thinning.m_stout,
             .m_root = 0.9f,
             .m_tip = HAIR_TIP},
            [&](const Vec3&) { return roots[strands.m_roots[strand]].m_normal; });
    }
    return hair;
}

HairStrands headStrands(const HeadHair& head, const HairInks& inks, std::size_t most) {
    const Strands& strands = head.m_strands;
    HairStrands hair;
    const std::size_t count = std::min(strands.count(), most);
    const float each = static_cast<float>(strands.count()) / static_cast<float>(std::max<std::size_t>(count, 1));
    const float width = strands.m_width * std::sqrt(each);
    for (std::size_t place = 0; place < count; ++place) {
        const auto strand = static_cast<std::uint32_t>(static_cast<float>(place) * each);
        const std::vector<float> bends =
            bendsOf(strands.strand(strand), head.m_scale * STRAND_STRAY, head.m_scale * LONGEST_PIECE);
        addStrand(hair, strands, strand, bends, width, inkOf(HairInk::LOCK, inks));
    }
    return hair;
}

HairStrands shortStrands(const Strands& strands, HairInk ink, const HairInks& inks, std::size_t most) {
    HairStrands hair;
    const std::size_t count = std::min(strands.count(), most);
    const float each = static_cast<float>(strands.count()) / static_cast<float>(std::max<std::size_t>(count, 1));
    for (std::size_t place = 0; place < count; ++place) {
        const auto strand = static_cast<std::uint32_t>(static_cast<float>(place) * each);
        const std::vector<float> bends = evenly(std::clamp(strands.strand(strand).size(), std::size_t{2}, HAIR_POINTS));
        addStrand(hair, strands, strand, bends, strands.m_width * std::sqrt(each), inkOf(ink, inks));
    }
    return hair;
}

std::vector<std::uint32_t> strandsOf(std::span<const StrandPlace> places) {
    std::vector<std::uint32_t> strands;
    std::ranges::transform(places, std::back_inserter(strands), &StrandPlace::m_strand);
    std::ranges::sort(strands);
    strands.erase(std::ranges::unique(strands).begin(), strands.end());
    return strands;
}

StrandInfluences::StrandInfluences(
    std::span<const StrandPlace> places,
    std::span<const Export::Influences> influences) {
    for (std::size_t point = 0; point < places.size(); ++point) {
        m_known.push_back({places[point], influences[point]});
    }
    std::ranges::sort(
        m_known, {}, [](const Known& known) { return std::pair(known.m_place.m_strand, known.m_place.m_along); });
}

Export::Influences StrandInfluences::at(const StrandPlace& place) const {
    const auto after =
        std::ranges::lower_bound(m_known, std::pair(place.m_strand, place.m_along), {}, [](const Known& known) {
            return std::pair(known.m_place.m_strand, known.m_place.m_along);
        });
    const auto isOn = [&](auto known) { return known != m_known.end() && known->m_place.m_strand == place.m_strand; };
    if (after == m_known.begin() || !isOn(after - 1)) {
        return after->m_influences;
    }
    const auto before = after - 1;
    if (!isOn(after)) {
        return before->m_influences;
    }
    const float way = after->m_place.m_along - before->m_place.m_along;
    const float share = way > 0.0f ? (place.m_along - before->m_place.m_along) / way : 1.0f;
    return Export::mixed(before->m_influences, after->m_influences, share);
}

ColourImage hairPicture(const HairInks& inks, std::uint32_t side) {
    HairCanvas canvas(side);
    for (std::uint32_t lock = 0; lock <= LOCKS; ++lock) {
        const bool isBroad = lock == LOCKS;
        const float size = isBroad ? BROAD_COLUMN : LOCK_COLUMN;
        const std::vector<PaintedHair> hairs =
            hairsOf(lock, isBroad ? HAIRS_IN_BROAD : HAIRS_IN_LOCK, size / LOCK_COLUMN, inks.m_greying);
        const Vec3 around = blend(blend(inks.m_root, inks.m_tip, 0.5f), inks.m_grey, inks.m_greying);
        const float left = LOCK_COLUMN * static_cast<float>(lock);
        canvas.fill(left, left + size, [&](float across, float along) {
            Vec4 painted = Vec4::fromVec3(around, 0.0f);
            const float dark = 1.0f - ROOT_DARKNESS * (1.0f - smoothstep(0.0f, DARK_FOR, along));
            for (const PaintedHair& one : hairs) {
                const float sways = std::sin(along * 7.0f + one.m_phase) + 0.4f * std::sin(along * 19.0f - one.m_phase);
                const float middle = one.m_across + one.m_sway * sways * along;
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
