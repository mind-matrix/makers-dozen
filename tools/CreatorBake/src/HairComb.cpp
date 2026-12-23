#include "HairComb.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <limits>
#include <numbers>
#include <numeric>
#include <string_view>
#include <utility>
#include <vector>

#include "Easing.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::string_view TAG = "CreatorBake";
constexpr float PI = std::numbers::pi_v<float>;
constexpr Vec3 DOWN{0.0f, -1.0f, 0.0f};
/// How far the middle of the eyes is ahead of the axis of the head, which the styles are laid out around.
constexpr float EYES_AHEAD = 0.114f;
constexpr float GROWTH_STEP = 0.0085f;
constexpr float WIDEST_FALL = 0.125f;
constexpr float HOLD_REACH = 0.08f;
constexpr float LEAST_GAP = 0.0012f;
constexpr float SHORTEST_STRAND = 0.0015f;
constexpr float HEAD_HALF_WIDTH = 0.076f;
constexpr float HEAD_TOP = 0.108f;
constexpr float FACE_FRONT = 0.082f;
constexpr float FACE_HALF_WIDTH = 0.064f;
constexpr float FOREHEAD_TOP = 0.050f;
/// Where a parting ends on top of the head and where it is whole, from the head's axis forwards, and how far hair of
/// either side grows across it.
constexpr float PARTING_ENDS = -0.035f;
constexpr float PARTING_WHOLE = 0.040f;
constexpr float PARTING_RAGGED = 0.0055f;
constexpr float TAIL_RADIUS = 0.0155f;
constexpr float POINT_SPACING = 0.022f;
constexpr std::uint32_t MOST_POINTS = 34;
constexpr std::array<float, 3> WORN_LENGTHS{0.0f, 0.5f, 1.0f};
constexpr std::size_t GUIDES = 105;
constexpr std::size_t TIED_GUIDES = 5;
constexpr float LONG_ENOUGH = 0.55f;
/// By how many more strands than the style shows are combed, for heads that have lost some.
constexpr float SPARE = 1.2f;
/// A strand is a stray when fewer than `COMPANY` others run within `COMPANY_REACH` metres of it at one of the shares of
/// their lengths `COMPANY_AT`.
constexpr std::size_t COMPANY = 10;
constexpr float COMPANY_REACH = 0.012f;
constexpr std::array<float, 3> COMPANY_AT{0.5f, 0.75f, 1.0f};
constexpr float FAR = std::numeric_limits<float>::max();
/// Fine hair grows this close to the edge of the hair, in metres, where the style's own is at least `FRINGE_FROM` long.
/// It lies as the `FRINGE_COMPANY` closest strands do after `FRINGE_AHEAD` metres.
constexpr float FRINGE_DEPTH = 0.012f;
constexpr float FRINGE_FROM = 0.012f;
constexpr float FRINGE_AHEAD = 0.014f;
constexpr std::size_t FRINGE_COMPANY = 4;
/// How deep behind the edge strands are told apart, in metres.
constexpr float DEEPEST = 0.0255f;

/// How far hair stays off the skin: just off it on the head, and on top of the clothes below the neck.
struct Clearance {
    float m_clothing = 0.0f;

    [[nodiscard]] float at(const Vec3& point) const {
        return LEAST_GAP + m_clothing * (1.0f - smoothstep(-0.20f, -0.15f, point.y));
    }
};

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

/// `value` turned to a unit vector, or `otherwise` when it has no direction.
Vec3 directionOr(const Vec3& value, const Vec3& otherwise) {
    return dot(value, value) > 1.0e-14f ? normalize(value) : otherwise;
}

/// Grows the strands of one head.
class Comb final {
public:
    Comb(const DistanceField& skin, HairStyle worn, const HairStyling& style, const Clearance& clearance) :
            m_skin(skin), m_worn(worn), m_style(style), m_clearance(clearance) {
        m_tie = Vec3{0.0f, 0.052f, -0.088f - EYES_AHEAD};
        if (style.m_combing == Combing::TIED) {
            m_tie = pushedOut(m_tie, 0.012f);
            growTail();
        }
    }

    [[nodiscard]] const Vec3& tie() const noexcept {
        return m_tie;
    }

    /// Grows a strand from `root` into `path`, the hair being worn `worn` long from 0 to 1, and gives its length; 0
    /// when nothing grows.
    float grow(const HairRoot& root, std::uint32_t number, float worn, std::vector<Vec3>& path) const {
        path.clear();
        const float height = root.m_position.y;
        const float top = smoothstep(0.045f, 0.082f, height);
        const float behind = smoothstep(0.030f, -0.060f, (root.m_position.z + EYES_AHEAD));
        const float crown = 1.0f - m_style.m_shorterBehind * behind;
        const float parting = m_style.m_parting * HEAD_HALF_WIDTH +
                              PARTING_RAGGED * (scatterAround(number, 9) + scatterAround(number, 10));
        const float side = root.m_position.x > parting ? 1.0f : -1.0f;
        const float full = side > 0.0f ? m_style.m_narrowSide : 1.0f;
        const float longest =
            (m_style.m_sides.at(worn) + (m_style.m_top.at(worn) - m_style.m_sides.at(worn)) * top * crown * full) *
            (0.80f + 0.20f * root.m_length) * (1.0f - 0.12f * scatter(number, 1));
        if (longest < SHORTEST_STRAND) {
            return 0.0f;
        }
        const float cut =
            (m_style.m_cut.at(worn) + 0.012f * scatterAround(number, 2) +
             0.05f * scatter(number, 3) * scatter(number, 4));
        const float layer = full * (0.60f * smoothstep(-0.02f, HEAD_TOP, height) + 0.40f * scatter(number, 5));
        const float step = std::min(GROWTH_STEP, longest / 4.0f);
        Vec3 point = root.m_position;
        Vec3 direction = normalize(root.m_direction + combed(root, point, side) * 0.35f);
        path.push_back(point);
        float passed = 0.0f;
        while (passed < longest) {
            const float comb = m_style.m_combStrength * std::exp(-passed / (m_style.m_combReach));
            const float fall = m_style.m_weight * smoothstep(0.0f, 0.05f, passed);
            Vec3 pull = alongSkin(point, combed(root, point, side), m_style.m_lift * full) * comb + DOWN * fall;
            pull = pull + awayFromFace(point) * 60.0f + held(point, layer, passed) + besideShoulders(root, point);
            direction = normalize(direction + pull * step);
            Vec3 next = point + direction * step;
            const float tucked = m_style.m_tucked * smoothstep(0.085f, 0.030f, next.y);
            const float volume = m_style.m_volume * (1.0f - tucked) * smoothstep(0.0f, 0.045f, passed);
            const float off = m_clearance.at(next) + layer * volume;
            next = pushedOut(next, off);
            direction = directionOr(next - point, direction);
            next = point + direction * step;
            if (next.y < cut) {
                const float share = (point.y - cut) / std::max(point.y - next.y, 1.0e-5f);
                path.push_back(mix(point, next, std::clamp(share, 0.05f, 1.0f)));
                passed += step * std::clamp(share, 0.05f, 1.0f);
                break;
            }
            path.push_back(next);
            point = next;
            passed += step;
            if (strays(point) || crossesFace(point)) {
                return 0.0f;
            }
            if (m_style.m_combing == Combing::TIED && length(m_tie - point) < 0.016f) {
                return passed + followTail(number, path, longest);
            }
        }
        return passed;
    }

private:
    [[nodiscard]] Vec3 pushedOut(const Vec3& point, float gap) const {
        const SurfaceDistance near = m_skin.at(point);
        return near.m_distance < gap ? point + near.m_outward * (gap - near.m_distance) : point;
    }

    /// `way` without the part of it that leaves the skin for good, so hair combed over the head follows its curve.
    [[nodiscard]] Vec3 alongSkin(const Vec3& point, const Vec3& way, float lift) const {
        if (m_style.m_combing == Combing::OUTWARD || m_style.m_combing == Combing::TIED) {
            return way;
        }
        const Vec3 outward = m_skin.at(point).m_outward;
        const float leaves = dot(way, outward);
        return leaves > lift ? way - outward * (leaves - lift) : way;
    }

    /// Draws hair that leaves the skull back to it, so the hair lies around the head in its layer.
    [[nodiscard]] Vec3 held(const Vec3& point, float layer, float passed) const {
        const float height = point.y;
        const float volume = m_style.m_volume * (1.0f - m_style.m_tucked * smoothstep(0.085f, 0.030f, height));
        const SurfaceDistance near = m_skin.at(point);
        const float off = near.m_distance - (LEAST_GAP + layer * volume);
        if (m_style.m_hold <= 0.0f || off <= 0.0f || near.m_distance > HOLD_REACH) {
            return {};
        }
        const float skull = smoothstep(-0.06f, 0.0f, height) * smoothstep(0.01f, 0.03f, passed);
        return near.m_outward * (-m_style.m_hold * skull * std::min(off / 0.006f, 1.0f));
    }

    /// The way the comb draws hair at `point`.
    [[nodiscard]] Vec3 combed(const HairRoot& root, const Vec3& point, float side) const {
        const float front = smoothstep(-0.02f, 0.10f, (point.z + EYES_AHEAD));
        const float height = point.y;
        switch (m_style.m_combing) {
            case Combing::OUTWARD:
                return normalize(root.m_normal + Vec3{0.0f, 0.25f, 0.0f});
            case Combing::FORWARD: {
                const float top = smoothstep(0.05f, 0.09f, height);
                const float lift = 0.55f * front * top;
                return normalize(mix(Vec3{0.0f, -0.8f, 0.35f}, Vec3{point.x * 3.0f, lift, 0.9f}, top));
            }
            case Combing::PARTED: {
                const float top = smoothstep(0.03f, 0.085f, height);
                const float back = m_worn == HairStyle::SIDE_PART
                                       ? 0.45f + 1.1f * smoothstep(0.055f, 0.095f, (point.z + EYES_AHEAD))
                                       : 0.55f * front;
                const float lift = m_worn == HairStyle::SIDE_PART ? 0.42f * front * -side : 0.10f;
                const float ahead = smoothstep(PARTING_ENDS, PARTING_WHOLE, (point.z + EYES_AHEAD));
                const Vec3 behind{point.x * 7.0f, 0.0f, -1.0f};
                return normalize(
                    mix(Vec3{side * 0.10f, -0.9f, -0.30f}, mix(behind, Vec3{side, lift, -back}, ahead), top));
            }
            case Combing::BACK: {
                const float top = smoothstep(0.02f, 0.08f, height);
                return normalize(mix(Vec3{0.0f, -0.55f, -0.85f}, Vec3{0.0f, 0.50f * front, -1.0f}, top));
            }
            case Combing::TIED:
                return normalize(m_tie - point);
        }
        return root.m_normal;
    }

    /// Whether falling hair has slid off the side of a shoulder.
    [[nodiscard]] bool strays(const Vec3& point) const {
        return point.y < -0.09f && std::abs(point.x) > WIDEST_FALL;
    }

    /// Whether hair worn long hangs over the forehead rather than beside it.
    [[nodiscard]] bool crossesFace(const Vec3& point) const {
        return m_style.m_cut.m_longest > -5.0f && std::abs(point.x) < FACE_HALF_WIDTH * 0.8f &&
               point.y < FOREHEAD_TOP && point.y > -0.13f && point.z + EYES_AHEAD > FACE_FRONT * 0.75f;
    }

    /// Lets falling hair part at the shoulders: most of it lies on the back, the hair from the temples on the chest.
    [[nodiscard]] Vec3 besideShoulders(const HairRoot& root, const Vec3& point) const {
        const float height = point.y;
        if (m_style.m_cut.m_longest < -5.0f || height > -0.09f) {
            return {};
        }
        const float x = point.x;
        const float close = 1.0f - smoothstep(0.012f, 0.035f, m_skin.at(point).m_distance);
        const float shoulders = close * smoothstep(0.03f, 0.07f, std::abs(x)) * smoothstep(-0.32f, -0.24f, height);
        const float outside = close * smoothstep(0.085f, 0.115f, std::abs(x));
        const float forward = root.m_position.z + EYES_AHEAD > 0.050f ? 12.0f : -10.0f;
        return Vec3{(x > 0.0f ? -9.0f : 9.0f) * outside, 0.0f, forward * shoulders};
    }

    /// Keeps falling hair to the sides of the face.
    [[nodiscard]] Vec3 awayFromFace(const Vec3& point) const {
        const bool longHair = m_style.m_cut.m_longest > -5.0f;
        const float x = point.x;
        const float height = point.y;
        if (!longHair || point.z + EYES_AHEAD < FACE_FRONT * 0.55f || height > 0.075f || height < -0.13f) {
            return {};
        }
        const float inside = 1.0f - smoothstep(FACE_HALF_WIDTH * 0.75f, FACE_HALF_WIDTH * 1.25f, std::abs(x));
        const float side = x > m_style.m_parting * HEAD_HALF_WIDTH ? 1.0f : -1.0f;
        return Vec3{side, 0.0f, -0.55f} * inside;
    }

    void growTail() {
        Vec3 point = m_tie;
        Vec3 direction = normalize(Vec3{0.0f, 0.25f, -1.0f});
        const float step = GROWTH_STEP;
        m_tail.push_back(point);
        for (int index = 0; index < 90; ++index) {
            const float passed = step * static_cast<float>(index);
            direction = normalize(direction + DOWN * (step * 34.0f));
            Vec3 next = pushedOut(point + direction * step, 0.024f * smoothstep(0.0f, 0.05f, passed));
            direction = directionOr(next - point, direction);
            point = point + direction * step;
            m_tail.push_back(point);
        }
    }

    /// Continues `path` down the tail, up to `longest` metres from the tie, and gives the length added.
    float followTail(std::uint32_t number, std::vector<Vec3>& path, float longest) const {
        const float turn = scatter(number, 6) * 2.0f * PI;
        const float reach = std::sqrt(scatter(number, 7)) * TAIL_RADIUS;
        const float whole = longest * (0.80f + 0.20f * scatter(number, 8)) - 0.12f;
        float passed = 0.0f;
        float added = length(m_tail.front() - path.back());
        for (std::size_t index = 1; index + 1 < m_tail.size() && passed < whole; ++index) {
            const Vec3 along = normalize(m_tail[index + 1] - m_tail[index - 1]);
            const Vec3 across = directionOr(cross(along, Vec3{0.0f, 0.0f, 1.0f}), Vec3{1.0f, 0.0f, 0.0f});
            const Vec3 up = cross(across, along);
            const float share = passed / whole;
            const float swell =
                0.24f + 0.76f * smoothstep(0.0f, 0.28f, share) * (1.0f - 0.72f * smoothstep(0.55f, 1.0f, share));
            const Vec3 next = m_tail[index] + (across * std::cos(turn) + up * std::sin(turn)) * (reach * swell);
            added += length(next - path.back());
            passed += length(m_tail[index + 1] - m_tail[index]);
            path.push_back(next);
        }
        return added;
    }

    const DistanceField& m_skin;
    HairStyle m_worn;
    const HairStyling& m_style;
    Clearance m_clearance{};
    Vec3 m_tie{};
    std::vector<Vec3> m_tail;
};

/// A strand combed at its longest.
struct Combed {
    std::uint16_t m_root = 0;
    std::vector<Vec3> m_points{};
    float m_whole = 0.0f;
    std::array<float, WORN_LENGTHS.size()> m_lengths{};
    /// How far along the strand it is tied.
    float m_tie = 0.0f;
};

/// `count` points evenly spaced along `path`, `length` metres long.
std::vector<Vec3> resampled(std::span<const Vec3> path, float length, std::uint32_t count) {
    std::vector<Vec3> points;
    std::size_t segment = 0;
    float passed = 0.0f;
    for (std::uint32_t index = 0; index < count; ++index) {
        const float wanted = length * static_cast<float>(index) / static_cast<float>(count - 1);
        while (segment + 2 < path.size()) {
            const float step = Junk::Core::length(path[segment + 1] - path[segment]);
            if (passed + step >= wanted) {
                break;
            }
            passed += step;
            ++segment;
        }
        const float step = Junk::Core::length(path[segment + 1] - path[segment]);
        points.push_back(
            mix(path[segment], path[segment + 1], step > 0.0f ? std::min((wanted - passed) / step, 1.0f) : 0.0f));
    }
    return points;
}

/// Whether `strand` runs on its own, away from the rest of `strands`.
bool isStray(const Combed& strand, std::span<const Combed> strands) {
    return std::ranges::any_of(COMPANY_AT, [&](float share) {
        const auto at = static_cast<std::size_t>(share * static_cast<float>(strand.m_points.size() - 1));
        std::size_t company = 0;
        for (std::size_t other = 0; other < strands.size() && company <= COMPANY; ++other) {
            const Vec3 between = strands[other].m_points[at] - strand.m_points[at];
            company += dot(between, between) < COMPANY_REACH * COMPANY_REACH ? 1u : 0u;
        }
        return company <= COMPANY;
    });
}

/// Where along `strand` it comes closest to `tie`.
float tiedAt(const Combed& strand, const Vec3& tie) {
    const auto closest =
        std::ranges::min_element(strand.m_points, {}, [&](const Vec3& point) { return dot(point - tie, point - tie); });
    return strand.m_whole * static_cast<float>(closest - strand.m_points.begin()) /
           static_cast<float>(strand.m_points.size() - 1);
}

/// How far apart two strands are, by their roots and tips; `tips` says how much the tips count.
float apart(const Combed& a, const Combed& b, float tips) {
    const Vec3 roots = a.m_points.front() - b.m_points.front();
    const Vec3 ends = a.m_points.back() - b.m_points.back();
    return dot(roots, roots) + dot(ends, ends) * tips;
}

/// Adds the fine hair at the edge of the hair to `out`, which lies the way the `strands` around it do.
void writeFringe(
    std::span<const HairRoot> roots,
    std::span<const float> hairline,
    std::span<const Combed> strands,
    ArrayFileWriter& out) {
    std::vector<std::uint16_t> grown;
    std::vector<std::int8_t> ways;
    std::vector<float> lengths;
    std::vector<std::size_t> order(strands.size());
    std::vector<float> squares(strands.size());
    for (std::size_t index = 0; index < roots.size(); ++index) {
        if (hairline[index] > FRINGE_DEPTH) {
            continue;
        }
        std::ranges::transform(strands, squares.begin(), [&](const Combed& strand) {
            const Vec3 between = strand.m_points.front() - roots[index].m_position;
            return dot(between, between);
        });
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::partial_sort(
            order, order.begin() + FRINGE_COMPANY, {}, [&](std::size_t at) { return squares[at]; });
        Vec3 way{};
        float length = 0.0f;
        for (const std::size_t at : std::span(order).first(FRINGE_COMPANY)) {
            const Combed& strand = strands[at];
            const auto last = static_cast<float>(strand.m_points.size() - 1);
            const float place = std::min(FRINGE_AHEAD / strand.m_whole, 1.0f) * last;
            const auto before = std::min(static_cast<std::size_t>(place), strand.m_points.size() - 2);
            const Vec3 ahead = strand.m_points[before] + (strand.m_points[before + 1] - strand.m_points[before]) *
                                                             (place - static_cast<float>(before));
            way = way + normalize(ahead - strand.m_points.front());
            length += strand.m_lengths[1] / static_cast<float>(FRINGE_COMPANY);
        }
        const Vec3 normal = roots[index].m_normal;
        const Vec3 flat = way - normal * dot(way, normal);
        if (length < FRINGE_FROM || dot(flat, flat) < 1.0e-6f) {
            continue;
        }
        const Vec3 unit = normalize(flat) * 127.0f;
        grown.push_back(static_cast<std::uint16_t>(index));
        for (const float part : {unit.x, unit.y, unit.z}) {
            ways.push_back(static_cast<std::int8_t>(std::lround(part)));
        }
        lengths.push_back(std::min(length, 0.10f));
    }
    out.add<std::uint16_t>("fringe", grown, 1);
    out.add<std::int8_t>("fringeWays", ways, 3);
    out.addQuantized<std::uint16_t>("fringeLengths", lengths, 1);
}

/// The strands of `strands` the others swing with: some of the longest, spread over the head, or a few of those tied.
std::vector<std::uint16_t> chooseGuides(std::span<const Combed> strands, bool tied) {
    float longest = 0.0f;
    for (const Combed& strand : strands) {
        longest = std::max(longest, strand.m_whole - strand.m_tie);
    }
    std::vector<std::uint16_t> guides;
    for (std::size_t index = 0; index < strands.size() && guides.size() < (tied ? TIED_GUIDES : GUIDES); ++index) {
        if (strands[index].m_whole - strands[index].m_tie >= longest * LONG_ENOUGH) {
            guides.push_back(static_cast<std::uint16_t>(index));
        }
    }
    return guides;
}

/// The two guides closest to a strand, and the share of the first.
struct Held {
    std::array<std::uint8_t, 2> m_guides{};
    std::uint8_t m_share = 255;
};

Held holdOf(const Combed& strand, std::span<const Combed> strands, std::span<const std::uint16_t> guides) {
    std::array<float, 2> least{FAR, FAR};
    Held held;
    for (std::size_t guide = 0; guide < guides.size(); ++guide) {
        const float distance = apart(strand, strands[guides[guide]], 0.5f);
        if (distance < least[0]) {
            least = {distance, least[0]};
            held.m_guides = {static_cast<std::uint8_t>(guide), held.m_guides[0]};
        } else if (distance < least[1]) {
            least[1] = distance;
            held.m_guides[1] = static_cast<std::uint8_t>(guide);
        }
    }
    if (least[1] < FAR) {
        const float near = std::sqrt(least[0]);
        const float far = std::sqrt(least[1]);
        held.m_share = static_cast<std::uint8_t>(std::lround(far / std::max(near + far, 1.0e-6f) * 255.0f));
    }
    return held;
}

void write(
    std::span<const Combed> strands,
    std::span<const float> hairline,
    const HairStyling& styling,
    ArrayFileWriter& out) {
    const std::size_t locks = std::min<std::size_t>(std::max(styling.m_locks, 1u), strands.size());
    const std::vector<std::uint16_t> guides = chooseGuides(strands, styling.m_combing == Combing::TIED);
    std::vector<std::uint16_t> roots;
    std::vector<float> starts;
    std::vector<std::int8_t> steps;
    std::vector<float> lengths;
    std::vector<float> wholes;
    std::vector<std::uint16_t> belongs;
    std::vector<std::uint8_t> guided;
    std::vector<std::uint8_t> shares;
    std::vector<float> ties;
    std::vector<std::uint8_t> depths;
    for (std::size_t index = 0; index < strands.size(); ++index) {
        const Combed& strand = strands[index];
        roots.push_back(strand.m_root);
        depths.push_back(
            static_cast<std::uint8_t>(std::lround(std::min(hairline[strand.m_root] / DEEPEST, 1.0f) * 255.0f)));
        starts.insert(starts.end(), {strand.m_points[0].x, strand.m_points[0].y, strand.m_points[0].z});
        const float unit = strand.m_whole / (static_cast<float>(strand.m_points.size() - 1) * 127.0f);
        Vec3 reached = strand.m_points.front();
        for (const Vec3& point : std::span(strand.m_points).subspan(1)) {
            const Vec3 move = (point - reached) * (1.0f / unit);
            const auto whole = [](float value) {
                return static_cast<std::int8_t>(std::lround(std::clamp(value, -127.0f, 127.0f)));
            };
            const std::array<std::int8_t, 3> step{whole(move.x), whole(move.y), whole(move.z)};
            steps.insert(steps.end(), step.begin(), step.end());
            reached =
                reached +
                Vec3{static_cast<float>(step[0]), static_cast<float>(step[1]), static_cast<float>(step[2])} * unit;
        }
        lengths.insert(lengths.end(), strand.m_lengths.begin(), strand.m_lengths.end());
        wholes.push_back(strand.m_whole);
        std::size_t lock = index;
        float least = index < locks ? 0.0f : FAR;
        for (std::size_t other = 0; other < locks && index >= locks; ++other) {
            const float distance = apart(strand, strands[other], 0.12f);
            if (distance < least) {
                least = distance;
                lock = other;
            }
        }
        belongs.push_back(static_cast<std::uint16_t>(lock));
        const Held held = holdOf(strand, strands, guides);
        guided.insert(guided.end(), held.m_guides.begin(), held.m_guides.end());
        shares.push_back(held.m_share);
        ties.push_back(strand.m_tie);
    }
    out.add<std::uint16_t>("roots", roots, 1);
    out.addQuantized<std::int16_t>("starts", starts, 3);
    out.add<std::int8_t>("steps", steps, static_cast<std::uint32_t>((strands[0].m_points.size() - 1) * 3));
    out.addQuantized<std::uint16_t>("lengths", lengths, 3);
    out.addQuantized<std::uint16_t>("wholes", wholes, 1);
    out.add<std::uint16_t>("locks", belongs, 1);
    out.add<std::uint16_t>("guides", guides, 1);
    out.add<std::uint8_t>("guided", guided, 2);
    out.add<std::uint8_t>("guideShares", shares, 1);
    out.addQuantized<std::uint16_t>("ties", ties, 1);
    out.add<std::uint8_t>("depths", depths, 1, DEEPEST / 255.0f);
}

}  // namespace

void combStyle(
    HairStyle style,
    std::span<const HairRoot> roots,
    std::span<const float> hairline,
    const DistanceField& skin,
    float clothing,
    ArrayFileWriter& out) {
    const HairStyling styling = stylingOf(style);
    const Clearance clearance{.m_clothing = clothing};
    const Comb comb(skin, style, styling, clearance);
    const auto most =
        std::min(static_cast<std::size_t>(static_cast<float>(roots.size()) * styling.m_share * SPARE), roots.size());
    std::vector<Combed> strands;
    std::vector<std::vector<Vec3>> paths;
    std::vector<Vec3> path;
    float longest = 0.0f;
    for (std::uint32_t index = 0; index < roots.size() && strands.size() < most; ++index) {
        Combed strand{.m_root = static_cast<std::uint16_t>(index)};
        for (std::size_t worn = 0; worn < WORN_LENGTHS.size(); ++worn) {
            strand.m_lengths[worn] = comb.grow(roots[index], index, WORN_LENGTHS[worn], path);
        }
        strand.m_whole = strand.m_lengths.back();
        if (strand.m_whole < SHORTEST_STRAND || path.size() < 2) {
            continue;
        }
        longest = std::max(longest, strand.m_whole);
        strands.push_back(std::move(strand));
        paths.push_back(path);
    }
    const std::uint32_t points =
        std::clamp(static_cast<std::uint32_t>(std::ceil(longest / POINT_SPACING)) + 1, styling.m_points, MOST_POINTS);
    for (std::size_t index = 0; index < strands.size(); ++index) {
        strands[index].m_points = resampled(paths[index], strands[index].m_whole, points);
        if (styling.m_combing == Combing::TIED) {
            strands[index].m_tie = tiedAt(strands[index], comb.tie());
        }
    }
    std::vector<Combed> tidy;
    std::ranges::copy_if(
        strands, std::back_inserter(tidy), [&](const Combed& strand) { return !isStray(strand, strands); });
    JUNK_LOG_INFO(TAG, "combed: style=", hairFile(style), ", strands=", tidy.size(), ", of=", strands.size());
    write(tidy, hairline, styling, out);
    writeFringe(roots, hairline, tidy, out);
}

}  // namespace MakersDozen::Creator
