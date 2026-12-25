#include "MakersDozen/Creator/Hairdo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string_view>

#include "Easing.h"
#include "Junk/Core/Log.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float PI = std::numbers::pi_v<float>;
constexpr Vec3 DOWN{0.0f, -1.0f, 0.0f};
constexpr float LEAST_GAP = 0.0012f;
constexpr float CLOTHED_BELOW = -0.20f;
constexpr float BARE_ABOVE = -0.15f;
constexpr float SHORTEST_STRAND = 0.0015f;
constexpr float SWINGS_FROM = 0.12f;
/// How far from its root a strand reaches before it lies where the space around the head puts it.
constexpr float ROOTED = 0.035f;
constexpr std::uint32_t SMOOTHED_FROM = 10;
constexpr std::uint32_t FEWEST_POINTS = 3;
constexpr std::uint32_t GUIDE_NODES = 8;
constexpr std::size_t LENGTHS = 3;
constexpr float STEP_UNITS = 127.0f;
constexpr float SHARE_UNITS = 255.0f;
/// The fine hair along the edge of the hair: how thick it is, how many hairs grow from a follicle, how many points each
/// has, how long the shortest and the longest are, how far ahead of the edge they start, how far they part from the way
/// the style lies, how far they stand off the skin, and how round the head is under them. Lengths are in metres.
constexpr float FRINGE_WIDTH = 0.000095f;
constexpr std::uint32_t FRINGE_HAIRS = 2;
constexpr std::uint32_t FRINGE_POINTS = 5;
constexpr float FRINGE_SHORTEST = 0.006f;
constexpr float FRINGE_LONGEST = 0.030f;
constexpr float FRINGE_AHEAD = 0.0045f;
constexpr float FRINGE_PARTS = 0.55f;
constexpr float FRINGE_RISES = 0.0012f;
constexpr float SKULL_RADIUS = 0.085f;
/// Where hair is being lost, how far above the loss the threshold of a follicle that keeps its fine hair is.
constexpr float FRINGE_KEPT = 0.02f;

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

Vec3 directionOr(const Vec3& value, const Vec3& otherwise) {
    return dot(value, value) > 1.0e-14f ? normalize(value) : otherwise;
}

/// The place `passed` metres along `line`, whose points are `step` metres apart.
Vec3 along(std::span<const Vec3> line, float step, float passed) {
    const float at = std::clamp(passed / step, 0.0f, static_cast<float>(line.size() - 1));
    const std::size_t before = std::min(static_cast<std::size_t>(at), line.size() - 2);
    return mix(line[before], line[before + 1], at - static_cast<float>(before));
}

/// How strongly the strand `index` is drawn to its lock at `share` of its length. `kept`, which starts at 1, is how
/// much of the hold is left: a strand that comes `apart` from its lock does not find back to it.
float gathering(const HairStyling& styling, std::uint32_t index, float share, const Vec3& apart, float& kept) {
    const float amount = styling.m_gather * (0.55f + 0.45f * scatter(index, 11));
    kept = std::min(kept, 1.0f - smoothstep(0.015f, 0.045f, Junk::Core::length(apart)));
    return amount * kept * smoothstep(0.05f, 0.75f, share);
}

/// The share of its length at which the strand `index` of the lock `lock` ends.
float ends(const HairStyling& styling, std::uint32_t index, std::uint32_t lock) {
    return 1.0f - styling.m_uneven * (0.4f * scatter(lock, 20) + 0.6f * scatter(index, 21));
}

/// Waves or curls the strand `index` of the lock `lock`, `length` metres long, and lets it stray.
void curl(std::span<Vec3> strand, const HairStyling& styling, std::uint32_t index, std::uint32_t lock, float length) {
    const float ofLock = styling.m_coils ? 1.0f : 0.20f;
    const float own = styling.m_coils ? 0.22f : 0.06f;
    const float phase = (ofLock * scatter(lock, 12) + own * scatter(index, 13)) * 2.0f * PI;
    const float radius = styling.m_curlRadius * (0.70f + 0.45f * scatter(lock, 14) + 0.20f * scatter(index, 15));
    const float pitch = styling.m_curlPitch * (0.85f + 0.35f * ofLock * scatter(lock, 16));
    const float strayA = scatterAround(index, 17) * styling.m_stray;
    const float strayB = scatterAround(index, 18) * styling.m_stray;
    const float bend = 1.5f + 2.5f * scatter(index, 19);
    Vec3 before = strand.front();
    for (std::size_t point = 1; point < strand.size(); ++point) {
        const Vec3 line = strand[point];
        const Vec3 way = directionOr(strand[std::min(point + 1, strand.size() - 1)] - before, DOWN);
        before = line;
        const Vec3 across = directionOr(cross(way, Vec3{0.0f, 0.0f, 1.0f}), Vec3{1.0f, 0.0f, 0.0f});
        const Vec3 up = cross(across, way);
        const float share = static_cast<float>(point) / static_cast<float>(strand.size() - 1);
        const float passed = length * share;
        const float turn = phase + passed / pitch * 2.0f * PI;
        const float grown = radius * smoothstep(0.0f, styling.m_coils ? 0.02f : 0.12f, passed);
        const float sideways = styling.m_coils ? std::cos(turn) : std::sin(turn);
        const float upwards = styling.m_coils ? std::sin(turn) : 0.35f * std::sin(turn * 0.5f + phase);
        const float away = share * share;
        strand[point] = line + (across * sideways + up * upwards) * grown +
                        (across * strayA * std::cos(share * bend) + up * strayB * std::sin(share * bend + 1.0f)) * away;
    }
}

/// Takes kinks out of a strand, leaving its root and tip in place.
void smooth(std::span<Vec3> strand) {
    Vec3 before = strand.front();
    for (std::size_t point = 1; point + 1 < strand.size(); ++point) {
        const Vec3 own = strand[point];
        strand[point] = own * 0.5f + (before + strand[point + 1]) * 0.25f;
        before = own;
    }
}

/// Keeps a strand on the template out of its skin, and out of its clothes below the neck.
void keepOut(std::span<Vec3> strand, const HeadSpace& head) {
    for (Vec3& point : strand.subspan(1)) {
        const SurfaceDistance near = head.templateSkin().at(point);
        const float gap = LEAST_GAP + head.templateClothing() * (1.0f - smoothstep(CLOTHED_BELOW, BARE_ABOVE, point.y));
        if (near.m_distance < gap) {
            point = point + near.m_outward * (gap - near.m_distance);
        }
    }
}

}  // namespace

std::unique_ptr<Hairdo> Hairdo::create(const ArrayFile& file, HairStyle style, std::size_t rootCount) {
    const std::span<const std::uint16_t> roots = file.array<std::uint16_t>("roots");
    const std::span<const std::int16_t> starts = file.array<std::int16_t>("starts");
    const std::span<const std::int8_t> steps = file.array<std::int8_t>("steps");
    const std::span<const std::uint16_t> lengths = file.array<std::uint16_t>("lengths");
    const std::span<const std::uint16_t> wholes = file.array<std::uint16_t>("wholes");
    const std::span<const std::uint16_t> locks = file.array<std::uint16_t>("locks");
    const std::span<const std::uint16_t> guides = file.array<std::uint16_t>("guides");
    const std::span<const std::uint8_t> guided = file.array<std::uint8_t>("guided");
    const std::span<const std::uint8_t> shares = file.array<std::uint8_t>("guideShares");
    const std::span<const std::uint16_t> ties = file.array<std::uint16_t>("ties");
    const std::span<const std::uint8_t> depths = file.array<std::uint8_t>("depths");
    const std::span<const std::uint16_t> fringe = file.array<std::uint16_t>("fringe");
    const std::span<const std::int8_t> fringeWays = file.array<std::int8_t>("fringeWays");
    const std::span<const std::uint16_t> fringeLengths = file.array<std::uint16_t>("fringeLengths");
    const std::size_t count = roots.size();
    const bool sized = count > 0 && starts.size() == count * 3 && steps.size() % (count * 3) == 0 && !steps.empty() &&
                       lengths.size() == count * LENGTHS && wholes.size() == count && locks.size() == count &&
                       guided.size() == count * 2 && shares.size() == count && ties.size() == count &&
                       depths.size() == count && fringeWays.size() == fringe.size() * 3 &&
                       fringeLengths.size() == fringe.size();
    const auto isRoot = [&](std::uint16_t root) { return root < rootCount; };
    const bool sound = sized && std::ranges::all_of(roots, isRoot) && std::ranges::all_of(fringe, isRoot) &&
                       std::ranges::max(locks) < count &&
                       std::ranges::all_of(guides, [&](std::uint16_t strand) { return strand < count; }) &&
                       std::ranges::all_of(guided, [&](std::uint8_t guide) { return guide < guides.size(); });
    if (!sound) {
        JUNK_LOG_ERROR(TAG, "createHairdoFailed: reason=data, style=", static_cast<std::uint32_t>(style));
        return nullptr;
    }
    std::unique_ptr<Hairdo> hairdo(new Hairdo());
    hairdo->m_styling = stylingOf(style);
    hairdo->m_perStrand = static_cast<std::uint32_t>(steps.size() / (count * 3)) + 1;
    hairdo->m_roots.assign(roots.begin(), roots.end());
    hairdo->m_steps.assign(steps.begin(), steps.end());
    hairdo->m_locks.assign(locks.begin(), locks.end());
    hairdo->m_guideStrands.assign(guides.begin(), guides.end());
    hairdo->m_guided.assign(guided.begin(), guided.end());
    hairdo->m_shares.assign(shares.begin(), shares.end());
    const float placed = file.scale("starts");
    for (std::size_t strand = 0; strand < count; ++strand) {
        hairdo->m_starts.push_back(
            Vec3{
                static_cast<float>(starts[strand * 3]),
                static_cast<float>(starts[strand * 3 + 1]),
                static_cast<float>(starts[strand * 3 + 2])} *
            placed);
    }
    const auto metres = [&](std::span<const std::uint16_t> values, float scale, std::vector<float>& out) {
        out.resize(values.size());
        std::ranges::transform(
            values, out.begin(), [&](std::uint16_t value) { return static_cast<float>(value) * scale; });
    };
    metres(lengths, file.scale("lengths"), hairdo->m_lengths);
    metres(wholes, file.scale("wholes"), hairdo->m_wholes);
    metres(ties, file.scale("ties"), hairdo->m_ties);
    metres(fringeLengths, file.scale("fringeLengths"), hairdo->m_fringeLengths);
    std::ranges::transform(depths, std::back_inserter(hairdo->m_depths), [&](std::uint8_t depth) {
        return static_cast<float>(depth) * file.scale("depths");
    });
    hairdo->m_fringe.assign(fringe.begin(), fringe.end());
    for (std::size_t hair = 0; hair < fringe.size(); ++hair) {
        const std::span<const std::int8_t> way = fringeWays.subspan(hair * 3, 3);
        hairdo->m_fringeWays.push_back(directionOr(
            Vec3{static_cast<float>(way[0]), static_cast<float>(way[1]), static_cast<float>(way[2])}, DOWN));
    }
    return hairdo;
}

float Hairdo::length(std::size_t strand, float worn) const {
    const std::span<const float> lengths = std::span(m_lengths).subspan(strand * LENGTHS, LENGTHS);
    const float at = std::clamp(worn, 0.0f, 1.0f) * static_cast<float>(LENGTHS - 1);
    const std::size_t before = std::min(static_cast<std::size_t>(at), LENGTHS - 2);
    return lengths[before] + (lengths[before + 1] - lengths[before]) * (at - static_cast<float>(before));
}

void Hairdo::line(std::size_t strand, std::span<Vec3> out) const {
    const std::size_t steps = m_perStrand - 1;
    const float unit = m_wholes[strand] / (static_cast<float>(steps) * STEP_UNITS);
    const std::span<const std::int8_t> moves = std::span(m_steps).subspan(strand * steps * 3, steps * 3);
    out[0] = m_starts[strand];
    for (std::size_t step = 0; step < steps; ++step) {
        const std::span<const std::int8_t> move = moves.subspan(step * 3, 3);
        out[step + 1] =
            out[step] +
            Vec3{static_cast<float>(move[0]), static_cast<float>(move[1]), static_cast<float>(move[2])} * unit;
    }
}

GuideHairs Hairdo::guides(const HeadSpace& head, std::span<const Vec3> lockLines, float worn) const {
    GuideHairs guides{.m_perGuide = GUIDE_NODES};
    std::vector<Vec3> own(m_perStrand);
    for (const std::uint16_t strand : m_guideStrands) {
        line(strand, own);
        const float whole = std::max(length(strand, worn), m_ties[strand] + SHORTEST_STRAND);
        const std::size_t lock = m_locks[strand];
        const float step = m_wholes[strand] / static_cast<float>(m_perStrand - 1);
        const float lockStep = m_wholes[lock] / static_cast<float>(m_perStrand - 1);
        float kept = 1.0f;
        for (std::uint32_t node = 0; node < GUIDE_NODES; ++node) {
            const float share = static_cast<float>(node) / static_cast<float>(GUIDE_NODES - 1);
            const float passed = m_ties[strand] + (whole - m_ties[strand]) * share;
            Vec3 point = along(own, step, passed);
            const Vec3 apart = along(lockLines.subspan(lock * m_perStrand, m_perStrand), lockStep, passed) - point;
            point = point + apart * gathering(m_styling, strand, passed / whole, apart, kept);
            guides.m_points.push_back(head.fitted(point));
        }
    }
    return guides;
}

Strands Hairdo::fringe(std::span<const HairRoot> roots, const CharacterRecipe& recipe, float scale) const {
    Strands strands;
    strands.m_width = FRINGE_WIDTH;
    std::array<Vec3, FRINGE_POINTS> hair{};
    for (std::uint32_t copy = 0; copy < FRINGE_HAIRS; ++copy) {
        for (std::uint32_t index = 0; index < m_fringe.size(); ++index) {
            const HairRoot& root = roots[m_fringe[index]];
            const std::uint32_t seed = index * FRINGE_HAIRS + copy;
            if (root.m_threshold < recipe.m_recession + (recipe.m_recession > 0.0f ? FRINGE_KEPT : 0.0f) ||
                scatter(seed, 41) > 0.35f + 0.65f * recipe.m_hairDensity) {
                continue;
            }
            const float reach = scatter(seed, 42);
            const float length =
                std::min(FRINGE_SHORTEST + (FRINGE_LONGEST - FRINGE_SHORTEST) * reach * reach, m_fringeLengths[index]) *
                scale;
            const Vec3 aside = cross(root.m_normal, m_fringeWays[index]);
            const float parts = scatterAround(seed, 43) * FRINGE_PARTS;
            const float bends = scatterAround(seed, 44) * FRINGE_PARTS;
            const Vec3 start = root.m_position - m_fringeWays[index] * (FRINGE_AHEAD * scatter(seed, 45) * scale) +
                               aside * (0.001f * scatterAround(seed, 46) * scale);
            for (std::uint32_t point = 0; point < FRINGE_POINTS; ++point) {
                const float share = static_cast<float>(point) / static_cast<float>(FRINGE_POINTS - 1);
                const float passed = length * share;
                const float rise = FRINGE_RISES * scale * (0.3f + scatter(seed, 47)) * share * (2.0f - share);
                hair[point] = start + m_fringeWays[index] * passed + aside * (passed * (parts + bends * share)) +
                              root.m_normal * (rise - 0.0003f - passed * passed / (2.0f * SKULL_RADIUS * scale));
            }
            if (m_styling.m_coils) {
                curl(hair, m_styling, seed, seed, length);
            }
            strands.m_points.insert(strands.m_points.end(), hair.begin(), hair.end());
            strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
            strands.m_roots.push_back(m_fringe[index]);
        }
    }
    return strands;
}

WornHair Hairdo::wear(
    const HeadSpace& head,
    std::span<const HairRoot> roots,
    const CharacterRecipe& recipe,
    float detail) const {
    WornHair worn;
    const auto points = std::max(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(m_styling.m_points) * detail)),
        std::min(FEWEST_POINTS, m_styling.m_points));
    const auto most = static_cast<std::size_t>(
        static_cast<float>(roots.size()) * m_styling.m_share * (0.35f + 0.65f * recipe.m_hairDensity));
    std::size_t locks = 0;
    for (const std::uint16_t lock : m_locks) {
        locks = std::max<std::size_t>(locks, std::size_t{lock} + 1);
    }
    std::vector<Vec3> lockLines(locks * m_perStrand);
    for (std::size_t lock = 0; lock < locks; ++lock) {
        line(lock, std::span(lockLines).subspan(lock * m_perStrand, m_perStrand));
    }
    std::vector<float> guideLengths;
    float longest = 0.0f;
    for (const std::uint16_t strand : m_guideStrands) {
        const float own = length(strand, recipe.m_hairLength);
        guideLengths.push_back(std::max(own - m_ties[strand], SHORTEST_STRAND));
        longest = std::max(longest, own);
    }
    const bool swings = longest > SWINGS_FROM && recipe.m_hairStyle != HairStyle::AFRO;
    if (swings) {
        worn.m_guides = guides(head, lockLines, recipe.m_hairLength);
    }
    worn.m_strands.m_width = m_styling.m_width;
    worn.m_strands.m_points.reserve(std::min(most, m_roots.size()) * points);
    worn.m_fringe = fringe(roots, recipe, head.scale());
    std::vector<Vec3> own(m_perStrand);
    std::vector<Vec3> strand(points);
    for (std::uint32_t index = 0; index < m_roots.size() && worn.m_strands.count() < most; ++index) {
        const std::size_t lock = m_locks[index];
        const float whole = length(index, recipe.m_hairLength) * ends(m_styling, index, m_locks[index]);
        const HairRoot& root = roots[m_roots[index]];
        if (root.m_threshold < recipe.m_recession || whole < SHORTEST_STRAND) {
            continue;
        }
        line(index, own);
        const std::span<const Vec3> lockLine = std::span(lockLines).subspan(lock * m_perStrand, m_perStrand);
        const float step = m_wholes[index] / static_cast<float>(m_perStrand - 1);
        const float lockStep = m_wholes[lock] / static_cast<float>(m_perStrand - 1);
        float kept = 1.0f;
        for (std::uint32_t point = 0; point < points; ++point) {
            const float share = static_cast<float>(point) / static_cast<float>(points - 1);
            strand[point] = along(own, step, whole * share);
            const Vec3 apart = along(lockLine, lockStep, whole * share) - strand[point];
            strand[point] = strand[point] + apart * gathering(m_styling, index, share, apart, kept);
        }
        curl(strand, m_styling, index, static_cast<std::uint32_t>(lock), whole);
        if (!m_styling.m_coils && points >= SMOOTHED_FROM) {
            smooth(strand);
            smooth(strand);
        }
        keepOut(strand, head);
        const Vec3 rooted = root.m_position - head.fitted(strand.front());
        for (std::uint32_t point = 0; point < points; ++point) {
            const float passed = whole * static_cast<float>(point) / static_cast<float>(points - 1);
            worn.m_strands.m_points.push_back(
                head.fitted(strand[point]) + rooted * (1.0f - smoothstep(0.0f, ROOTED, passed)));
        }
        worn.m_strands.m_starts.push_back(static_cast<std::uint32_t>(worn.m_strands.m_points.size()));
        worn.m_strands.m_roots.push_back(m_roots[index]);
        worn.m_depths.push_back(m_depths[index]);
        if (swings) {
            const std::array<std::uint8_t, 2> held{m_guided[index * 2], m_guided[index * 2 + 1]};
            worn.m_holds.push_back(
                {.m_guides = held,
                 .m_share = static_cast<float>(m_shares[index]) / SHARE_UNITS,
                 .m_from = std::min(m_ties[index] / whole, 1.0f),
                 .m_reaches = {whole / guideLengths[held[0]], whole / guideLengths[held[1]]}});
        }
    }
    return worn;
}

const HairStyling& Hairdo::styling() const noexcept {
    return m_styling;
}

}  // namespace MakersDozen::Creator
