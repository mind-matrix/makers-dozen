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
constexpr std::uint32_t SHORT_HEADER = 4;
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

HalfTexel texel(float x, float y, float z, float w) {
    return {halfOf(x), halfOf(y), halfOf(z), halfOf(w)};
}

HalfTexel texel(const Vec3& point, float w) {
    return texel(point.x, point.y, point.z, w);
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
    for (std::uint32_t index = 0; index < hair.m_strands.count(); ++index) {
        const std::span<HalfTexel> run =
            std::span(sheet.m_texels)
                .subspan(
                    std::size_t{index / sheet.m_columns} * sheet.m_width +
                        std::size_t{index % sheet.m_columns} * (SCALP_HEADER + sheet.m_points),
                    SCALP_HEADER + sheet.m_points);
        const GuideHold hold = hair.m_holds.empty() ? GuideHold{} : hair.m_holds[index];
        run[0] = texel(
            static_cast<float>(hold.m_guides[0]),
            static_cast<float>(hold.m_guides[1]),
            hold.m_share,
            scatter(index, 31));
        const std::span<const Vec3> strand = hair.m_strands.strand(index);
        run[1] = texel(
            hold.m_from,
            hold.m_reaches[0],
            hold.m_reaches[1],
            stoutness(index) * shareOfWidth(strand, hair.m_depths[index], shade));
        shadeAlong(strand, SHADED, measure, [&](std::size_t point, float seen) {
            run[SCALP_HEADER + point] = texel(strand[point] - centre, seen);
        });
    }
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
        run[0] = texel(moves.m_joints[0], moves.m_joints[1], moves.m_joints[2], moves.m_joints[3]);
        run[1] = texel(
            static_cast<float>(moves.m_weights[0]) / 255.0f,
            static_cast<float>(moves.m_weights[1]) / 255.0f,
            static_cast<float>(moves.m_weights[2]) / 255.0f,
            static_cast<float>(moves.m_weights[3]) / 255.0f);
        run[2] = texel(rough, scatter(index, 31));
        run[3] = texel(start - rough, stoutness(index));
        shadeAlong(
            strand,
            SHADED_SHORT,
            [&](const Vec3& point) { return shade.seen(point, root.m_normal); },
            [&](std::size_t point, float seen) { run[SHORT_HEADER + point] = texel(strand[point] - start, seen); });
    }
    return sheet;
}

}  // namespace MakersDozen::Creator
