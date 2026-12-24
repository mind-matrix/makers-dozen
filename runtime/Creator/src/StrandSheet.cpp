#include "StrandSheet.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "Easing.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t WIDEST = 2048;
constexpr std::uint32_t SCALP_HEADER = 2;
constexpr std::uint32_t SHORT_HEADER = 6;
constexpr std::uint32_t SMALLEST_EXPONENT = 113;
constexpr std::uint32_t LARGEST = 0x7BFF;
constexpr float COARSE = 16.0f;
/// How many points of a strand of the head and of a short one the shade is measured at; it is blended between them.
constexpr std::size_t SHADED = 5;
constexpr std::size_t SHADED_SHORT = 3;
/// Strands are thinner at the edge of the hair, down to `EDGE_STOUTNESS` of their width, `EDGE_DEPTH` metres deep, and
/// where few others run beside their outer halves, down to `STRAY_STOUTNESS`: as thick as hair is there, per metre.
constexpr float EDGE_STOUTNESS = 0.45f;
constexpr float EDGE_DEPTH = 0.011f;
constexpr float STRAY_STOUTNESS = 0.35f;
constexpr float STRAY_THICKNESS = 6.0f;
constexpr float COMPANY_THICKNESS = 60.0f;
/// A strand is buried where no point of it past its root sees more than `BURIED` of its surroundings. One of every
/// `BURIED_PER_STAND_IN` of them is drawn, as many times wider.
constexpr float BURIED = 0.22f;
constexpr std::uint32_t BURIED_PER_STAND_IN = 2;
/// The shares of the strands within which they are sorted.
constexpr std::array<float, 3> SHARES{0.25f, 0.5f, 1.0f};
/// How many strands apart those are that the sags are measured on, and the share of them that bend no further.
constexpr std::size_t MEASURED_APART = 24;
constexpr float MOST_STRANDS = 0.85f;

HalfTexel texel(float x, float y, float z, float w) {
    return {halfOf(x), halfOf(y), halfOf(z), halfOf(w)};
}

HalfTexel texel(const Vec3& point, float w) {
    return texel(point.x, point.y, point.z, w);
}

/// The point `place` points along `strand`, on the curve `HumanHair.slang` draws through them.
Vec3 onCurve(std::span<const Vec3> strand, float place) {
    const auto last = static_cast<int>(strand.size()) - 1;
    const int before = std::min(static_cast<int>(place), last - 1);
    const float past = place - static_cast<float>(before);
    const auto knot = [&](int at) { return strand[static_cast<std::size_t>(std::clamp(before + at, 0, last))]; };
    const Vec3 a = knot(-1);
    const Vec3 b = knot(0);
    const Vec3 c = knot(1);
    const Vec3 d = knot(2);
    const Vec3 bend = a * 2.0f - b * 5.0f + c * 4.0f - d;
    const Vec3 twist = (b - c) * 3.0f + d - a;
    return b + (c - a + (bend + twist * past) * past) * (0.5f * past);
}

/// How far `strand` bends away on average from straight pieces that are `halves` halves of the way between two points
/// long.
float sagOf(std::span<const Vec3> strand, std::uint32_t halves) {
    const auto end = static_cast<std::uint32_t>(strand.size() - 1) * 2;
    float sum = 0.0f;
    for (std::uint32_t from = 0; from < end; from += halves) {
        const auto start = static_cast<float>(from) * 0.5f;
        const auto stop = static_cast<float>(std::min(from + halves, end)) * 0.5f;
        const Vec3 middle = (onCurve(strand, start) + onCurve(strand, stop)) * 0.5f;
        sum += length(onCurve(strand, (start + stop) * 0.5f) - middle) * (stop - start);
    }
    return sum / static_cast<float>(strand.size() - 1);
}

/// How far most of `strands` bend away from the pieces of each of `RIBBON_LEVELS`; no less for longer pieces, which can
/// happen to meet a coil where it turns.
std::array<float, RIBBON_LEVELS.size()> sagsOf(const Strands& strands) {
    std::array<float, RIBBON_LEVELS.size()> sags{};
    std::vector<float> measured((strands.count() + MEASURED_APART - 1) / MEASURED_APART);
    const auto usual = static_cast<std::ptrdiff_t>(static_cast<float>(measured.size() - 1) * MOST_STRANDS);
    for (std::size_t level = 0; level < sags.size(); ++level) {
        for (std::size_t index = 0; index < measured.size(); ++index) {
            measured[index] = sagOf(strands.strand(index * MEASURED_APART), RIBBON_LEVELS[level]);
        }
        std::ranges::nth_element(measured, measured.begin() + usual);
        sags[level] = std::max(measured[static_cast<std::size_t>(usual)], level > 0 ? sags[level - 1] : 0.0f);
    }
    return sags;
}

StrandSheet emptySheet(const Strands& strands, std::uint32_t header) {
    StrandSheet sheet{.m_header = header};
    sheet.m_points = static_cast<std::uint32_t>(strands.strand(0).size());
    const auto count = static_cast<std::uint32_t>(strands.count());
    sheet.m_count = (count + STRANDS_PER_REPEAT - 1) / STRANDS_PER_REPEAT * STRANDS_PER_REPEAT;
    const std::uint32_t stride = header + sheet.m_points;
    sheet.m_columns = WIDEST / stride;
    sheet.m_width = sheet.m_columns * stride;
    sheet.m_height = (sheet.m_count + sheet.m_columns - 1) / sheet.m_columns;
    sheet.m_texels.assign(std::size_t{sheet.m_width} * sheet.m_height, HalfTexel{});
    sheet.m_sags = sagsOf(strands);
    return sheet;
}

/// Calls `shaded` with each point of `strand` and how much it sees, measured at up to `most` points, which is at most
/// `SHADED`, and blended between.
template <typename Measure, typename Shaded>
void shadeAlong(std::span<const Vec3> strand, std::size_t most, const Measure& measure, const Shaded& shaded) {
    std::array<float, SHADED> seen{};
    const std::size_t last = strand.size() - 1;
    const std::size_t measured = std::min(most, strand.size());
    for (std::size_t at = 0; at < measured; ++at) {
        seen[at] = measure(strand[at * last / (measured - 1)]);
    }
    for (std::size_t point = 0; point < strand.size(); ++point) {
        const float at = static_cast<float>(point * (measured - 1)) / static_cast<float>(last);
        const std::size_t before = std::min(static_cast<std::size_t>(at), measured - 2);
        const float past = at - static_cast<float>(before);
        shaded(point, seen[before] + (seen[before + 1] - seen[before]) * past);
    }
}

float stoutness(std::uint32_t index) {
    return 0.75f + 0.25f * scatter(index, 32);
}

/// How much of its width `strand` has where it grows `depth` metres behind the edge of the hair `shade` measured.
float shareOfWidth(std::span<const Vec3> strand, float depth, const HairShade& shade) {
    float company = 0.0f;
    const std::span<const Vec3> outer = strand.subspan(strand.size() / 2);
    for (const Vec3& point : outer) {
        company += shade.thickness(point) / static_cast<float>(outer.size());
    }
    return (EDGE_STOUTNESS + (1.0f - EDGE_STOUTNESS) * smoothstep(0.0f, EDGE_DEPTH, depth)) *
           (STRAY_STOUTNESS + (1.0f - STRAY_STOUTNESS) * smoothstep(STRAY_THICKNESS, COMPANY_THICKNESS, company));
}

/// A strand of the head's hair that is drawn.
struct DrawnStrand {
    std::uint32_t m_index = 0;
    /// How many times wider it is drawn.
    float m_width = 1.0f;
    /// The more, the more its points see.
    float m_seen = 0.0f;
};

/// Sorts `strands` so that the outermost come first, which hide those behind them before these are drawn. Only the
/// first share of the strands is drawn from afar, so each of `SHARES` keeps strands from everywhere.
void outermostFirst(std::vector<DrawnStrand>& strands) {
    std::size_t from = 0;
    for (const float share : SHARES) {
        const auto to = static_cast<std::size_t>(share * static_cast<float>(strands.size()));
        std::ranges::sort(std::span(strands).subspan(from, to - from), [](const DrawnStrand& a, const DrawnStrand& b) {
            return a.m_seen > b.m_seen;
        });
        from = to;
    }
}

}  // namespace

std::uint16_t halfOf(float value) noexcept {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t sign = (bits >> 16u) & 0x8000u;
    const std::uint32_t exponent = (bits >> 23u) & 0xFFu;
    const std::uint32_t mantissa = (bits & 0x7FFFFFu) | 0x800000u;
    if (exponent < SMALLEST_EXPONENT) {
        const std::uint32_t shift = SMALLEST_EXPONENT - exponent + 13u;
        const std::uint32_t small = shift > 24u ? 0u : (mantissa + (1u << (shift - 1u))) >> shift;
        return static_cast<std::uint16_t>(sign | small);
    }
    const std::uint32_t large = ((exponent - SMALLEST_EXPONENT + 1u) << 10u) + (((bits & 0x7FFFFFu) + 0x1000u) >> 13u);
    return static_cast<std::uint16_t>(sign | std::min(large, LARGEST));
}

StrandSheet layOutScalp(const WornHair& hair, const HairShade& shade, const Vec3& centre) {
    if (hair.m_strands.count() == 0) {
        return {};
    }
    StrandSheet sheet = emptySheet(hair.m_strands, SCALP_HEADER);
    const auto measure = [&](const Vec3& point) {
        const Vec3 level{centre.x, std::min(centre.y, point.y), centre.z};
        const Vec3 away = point - level;
        return shade.seen(point, dot(away, away) > 0.0f ? normalize(away) : Vec3{0.0f, 1.0f, 0.0f});
    };
    std::vector<HalfTexel> points(hair.m_strands.m_points.size());
    std::vector<DrawnStrand> drawn;
    drawn.reserve(hair.m_strands.count());
    std::uint32_t buried = 0;
    for (std::uint32_t index = 0; index < hair.m_strands.count(); ++index) {
        const std::span<const Vec3> strand = hair.m_strands.strand(index);
        const std::span<HalfTexel> own = std::span(points).subspan(hair.m_strands.m_starts[index], strand.size());
        DrawnStrand told{.m_index = index};
        float most = 0.0f;
        shadeAlong(strand, SHADED, measure, [&](std::size_t point, float seen) {
            own[point] = texel(strand[point] - centre, seen);
            most = std::max(most, point > 0 ? seen : 0.0f);
            told.m_seen += seen;
        });
        if (most >= BURIED || buried++ % BURIED_PER_STAND_IN == 0) {
            told.m_width = most >= BURIED ? 1.0f : static_cast<float>(BURIED_PER_STAND_IN);
            drawn.push_back(told);
        }
    }
    outermostFirst(drawn);
    for (std::size_t place = 0; place < drawn.size(); ++place) {
        const std::uint32_t index = drawn[place].m_index;
        const std::span<const Vec3> strand = hair.m_strands.strand(index);
        const std::span<HalfTexel> run =
            std::span(sheet.m_texels)
                .subspan(
                    place / sheet.m_columns * sheet.m_width + place % sheet.m_columns * (SCALP_HEADER + sheet.m_points),
                    SCALP_HEADER + sheet.m_points);
        const GuideHold hold = hair.m_holds.empty() ? GuideHold{} : hair.m_holds[index];
        run[0] = texel(
            static_cast<float>(hold.m_guides[0]),
            static_cast<float>(hold.m_guides[1]),
            hold.m_share,
            scatter(index, 31));
        run[1] = texel(
            hold.m_from,
            hold.m_reaches[0],
            hold.m_reaches[1],
            drawn[place].m_width * stoutness(index) * shareOfWidth(strand, hair.m_depths[index], shade));
        std::ranges::copy(
            std::span(points).subspan(hair.m_strands.m_starts[index], strand.size()), run.begin() + SCALP_HEADER);
    }
    const auto count = static_cast<std::uint32_t>(drawn.size());
    sheet.m_count = (count + STRANDS_PER_REPEAT - 1) / STRANDS_PER_REPEAT * STRANDS_PER_REPEAT;
    sheet.m_texels.resize(std::size_t{(sheet.m_count + sheet.m_columns - 1) / sheet.m_columns} * sheet.m_width);
    return sheet;
}

StrandSheet layOutShort(
    const Strands& strands,
    std::span<const HairRoot> roots,
    std::span<const JointInfluences> influences,
    const HairShade& shade) {
    if (strands.count() == 0) {
        return {};
    }
    StrandSheet sheet = emptySheet(strands, SHORT_HEADER);
    const auto coarse = [](float value) { return std::round(value * COARSE) / COARSE; };
    for (std::uint32_t index = 0; index < strands.count(); ++index) {
        const std::span<HalfTexel> run =
            std::span(sheet.m_texels)
                .subspan(
                    std::size_t{index / sheet.m_columns} * sheet.m_width +
                        std::size_t{index % sheet.m_columns} * (SHORT_HEADER + sheet.m_points),
                    SHORT_HEADER + sheet.m_points);
        const HairRoot& root = roots[strands.m_roots[index]];
        const JointInfluences& moves = influences[root.m_vertex];
        const std::span<const Vec3> strand = strands.strand(index);
        const Vec3 start = strand.front();
        const Vec3 rough{coarse(start.x), coarse(start.y), coarse(start.z)};
        for (std::size_t half = 0; half < 2; ++half) {
            const auto share = [&](std::size_t slot) {
                return static_cast<float>(moves.m_weights[slot * 2 + half]) / 255.0f;
            };
            run[half * 2] = texel(
                moves.m_joints[half], moves.m_joints[2 + half], moves.m_joints[4 + half], moves.m_joints[6 + half]);
            run[half * 2 + 1] = texel(share(0), share(1), share(2), share(3));
        }
        run[4] = texel(rough, scatter(index, 31));
        run[5] = texel(start - rough, stoutness(index));
        shadeAlong(
            strand,
            SHADED_SHORT,
            [&](const Vec3& point) { return shade.seen(point, root.m_normal); },
            [&](std::size_t point, float seen) { run[SHORT_HEADER + point] = texel(strand[point] - start, seen); });
    }
    return sheet;
}

}  // namespace MakersDozen::Creator
