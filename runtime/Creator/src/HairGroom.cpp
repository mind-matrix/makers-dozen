#include "MakersDozen/Creator/HairGroom.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

#include "Easing.h"
#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float PI = std::numbers::pi_v<float>;
constexpr Vec3 DOWN{0.0f, -1.0f, 0.0f};

/// Which way a style's hair is combed before it falls.
enum class Combing : std::uint32_t {
    OUTWARD,
    FORWARD,
    PARTED,
    BACK,
    TIED,
};

/// A length that depends on how long the hair is worn: at the shortest and at the longest.
struct LengthRange {
    float m_shortest = 0.0f;
    float m_longest = 0.0f;

    [[nodiscard]] float at(float amount) const noexcept {
        return m_shortest + (m_longest - m_shortest) * amount;
    }
};

/// How a style is cut, combed and curled. Lengths are in metres on the template's head.
struct Style {
    Combing m_combing = Combing::OUTWARD;
    /// The share of the scalp's follicles that are drawn, and how many points each strand has.
    float m_share = 1.0f;
    std::uint32_t m_points = 8;
    float m_width = 0.00012f;
    LengthRange m_top{};
    LengthRange m_sides{};
    /// By how much the top gets shorter towards the back of the head.
    float m_shorterBehind = 0.0f;
    /// How high above the eyes hair is cut off, whatever its length; negative for below.
    LengthRange m_cut{-10.0f, -10.0f};
    /// Where the parting is, as a share of the head's half width.
    float m_parting = 0.0f;
    /// How much of the length, volume and lift of the top the hair on the narrow side of the parting has.
    float m_narrowSide = 1.0f;
    /// How strongly the comb and the hair's weight bend a strand, per metre.
    float m_combStrength = 40.0f;
    float m_combReach = 0.08f;
    float m_weight = 20.0f;
    /// How strongly the comb may lift hair off the skin, as a share of its pull.
    float m_lift = 0.12f;
    /// How strongly hair that leaves the skull is drawn back to it, per metre.
    float m_hold = 34.0f;
    /// How far the outermost hair stands off the scalp.
    float m_volume = 0.008f;
    /// How much of that volume is gone at the temples.
    float m_tucked = 0.0f;
    std::uint32_t m_locks = 400;
    float m_gather = 0.6f;
    /// The radius and the length of one turn of a wave or a curl.
    float m_curlRadius = 0.0f;
    float m_curlPitch = 0.1f;
    /// Whether the hair turns around itself rather than swings from side to side.
    bool m_coils = false;
    /// How far single strands stray at their tips.
    float m_stray = 0.002f;
    float m_stiffness = 0.6f;
    float m_roughness = 0.34f;
};

Style styleOf(HairStyle style) {
    switch (style) {
        case HairStyle::BUZZ:
            return {
                .m_combing = Combing::FORWARD,
                .m_points = 3,
                .m_width = 0.00015f,
                .m_top = {0.004f, 0.012f},
                .m_sides = {0.003f, 0.007f},
                .m_combStrength = 30.0f,
                .m_weight = 0.0f,
                .m_volume = 0.0f,
                .m_locks = 0,
                .m_stray = 0.0006f,
                .m_roughness = 0.45f};
        case HairStyle::CROP:
            return {
                .m_combing = Combing::FORWARD,
                .m_points = 7,
                .m_width = 0.00020f,
                .m_top = {0.028f, 0.060f},
                .m_sides = {0.008f, 0.020f},
                .m_shorterBehind = 0.35f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.05f,
                .m_weight = 10.0f,
                .m_volume = 0.013f,
                .m_locks = 520,
                .m_gather = 0.62f,
                .m_curlRadius = 0.0015f,
                .m_curlPitch = 0.045f,
                .m_stray = 0.0035f,
                .m_stiffness = 0.9f,
                .m_roughness = 0.42f};
        case HairStyle::SIDE_PART:
            return {
                .m_combing = Combing::PARTED,
                .m_points = 10,
                .m_width = 0.00020f,
                .m_top = {0.065f, 0.110f},
                .m_sides = {0.012f, 0.030f},
                .m_shorterBehind = 0.45f,
                .m_parting = 0.42f,
                .m_narrowSide = 0.30f,
                .m_combStrength = 46.0f,
                .m_combReach = 0.10f,
                .m_weight = 13.0f,
                .m_lift = 0.42f,
                .m_volume = 0.018f,
                .m_tucked = 0.80f,
                .m_locks = 460,
                .m_gather = 0.55f,
                .m_curlRadius = 0.0016f,
                .m_curlPitch = 0.08f,
                .m_stray = 0.0030f,
                .m_stiffness = 0.85f,
                .m_roughness = 0.36f};
        case HairStyle::SWEPT_BACK:
            return {
                .m_combing = Combing::BACK,
                .m_points = 11,
                .m_width = 0.00020f,
                .m_top = {0.085f, 0.150f},
                .m_sides = {0.018f, 0.045f},
                .m_combStrength = 48.0f,
                .m_combReach = 0.16f,
                .m_weight = 12.0f,
                .m_lift = 0.40f,
                .m_volume = 0.020f,
                .m_locks = 420,
                .m_gather = 0.60f,
                .m_curlRadius = 0.0018f,
                .m_curlPitch = 0.10f,
                .m_stray = 0.0030f,
                .m_stiffness = 0.85f,
                .m_roughness = 0.33f};
        case HairStyle::BOB:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.80f,
                .m_points = 15,
                .m_width = 0.00024f,
                .m_top = {0.36f, 0.36f},
                .m_sides = {0.30f, 0.30f},
                .m_cut = {-0.078f, -0.135f},
                .m_parting = 0.22f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.10f,
                .m_weight = 26.0f,
                .m_volume = 0.021f,
                .m_locks = 360,
                .m_gather = 0.58f,
                .m_curlRadius = 0.0022f,
                .m_curlPitch = 0.16f,
                .m_stray = 0.0035f,
                .m_stiffness = 0.34f,
                .m_roughness = 0.30f};
        case HairStyle::LONG:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.72f,
                .m_points = 21,
                .m_width = 0.00026f,
                .m_top = {0.70f, 0.70f},
                .m_sides = {0.62f, 0.62f},
                .m_cut = {-0.24f, -0.46f},
                .m_parting = 0.04f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.10f,
                .m_weight = 40.0f,
                .m_volume = 0.019f,
                .m_locks = 420,
                .m_gather = 0.52f,
                .m_curlRadius = 0.0045f,
                .m_curlPitch = 0.24f,
                .m_stray = 0.0050f,
                .m_stiffness = 0.16f,
                .m_roughness = 0.29f};
        case HairStyle::WAVY:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.78f,
                .m_points = 26,
                .m_width = 0.00026f,
                .m_top = {0.62f, 0.62f},
                .m_sides = {0.54f, 0.54f},
                .m_cut = {-0.17f, -0.38f},
                .m_parting = 0.30f,
                .m_combStrength = 32.0f,
                .m_combReach = 0.10f,
                .m_weight = 34.0f,
                .m_volume = 0.024f,
                .m_locks = 230,
                .m_gather = 0.60f,
                .m_curlRadius = 0.0105f,
                .m_curlPitch = 0.095f,
                .m_stray = 0.0022f,
                .m_stiffness = 0.24f,
                .m_roughness = 0.36f};
        case HairStyle::CURLY:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.52f,
                .m_points = 36,
                .m_width = 0.00028f,
                .m_top = {0.11f, 0.24f},
                .m_sides = {0.09f, 0.22f},
                .m_parting = 0.15f,
                .m_combStrength = 16.0f,
                .m_combReach = 0.07f,
                .m_weight = 15.0f,
                .m_hold = 12.0f,
                .m_volume = 0.034f,
                .m_locks = 420,
                .m_gather = 0.80f,
                .m_curlRadius = 0.0085f,
                .m_curlPitch = 0.044f,
                .m_coils = true,
                .m_stray = 0.0050f,
                .m_stiffness = 0.55f,
                .m_roughness = 0.40f};
        case HairStyle::AFRO:
            return {
                .m_combing = Combing::OUTWARD,
                .m_share = 0.95f,
                .m_points = 16,
                .m_width = 0.00024f,
                .m_top = {0.030f, 0.105f},
                .m_sides = {0.024f, 0.090f},
                .m_combStrength = 30.0f,
                .m_combReach = 0.3f,
                .m_weight = 0.6f,
                .m_hold = 0.0f,
                .m_volume = 0.0f,
                .m_locks = 900,
                .m_gather = 0.45f,
                .m_curlRadius = 0.0030f,
                .m_curlPitch = 0.0105f,
                .m_coils = true,
                .m_stray = 0.0050f,
                .m_stiffness = 0.95f,
                .m_roughness = 0.58f};
        case HairStyle::PONYTAIL:
            return {
                .m_combing = Combing::TIED,
                .m_share = 0.72f,
                .m_points = 22,
                .m_width = 0.00025f,
                .m_top = {0.42f, 0.70f},
                .m_sides = {0.42f, 0.70f},
                .m_combStrength = 60.0f,
                .m_combReach = 10.0f,
                .m_weight = 0.0f,
                .m_hold = 0.0f,
                .m_volume = 0.0045f,
                .m_locks = 260,
                .m_gather = 0.55f,
                .m_curlRadius = 0.0040f,
                .m_curlPitch = 0.20f,
                .m_stray = 0.0035f,
                .m_stiffness = 0.20f,
                .m_roughness = 0.30f};
        case HairStyle::BALD:
        case HairStyle::COUNT:
            break;
    }
    return {.m_share = 0.0f};
}

constexpr float GROWTH_STEP = 0.0085f;
constexpr std::uint32_t SMOOTHED_FROM = 10;
constexpr float WIDEST_FALL = 0.125f;
constexpr float HOLD_REACH = 0.08f;
constexpr float LEAST_GAP = 0.0012f;
constexpr float SHORTEST_STRAND = 0.0015f;
constexpr float HEAD_HALF_WIDTH = 0.076f;
constexpr float HEAD_TOP = 0.108f;
constexpr float FACE_FRONT = 0.082f;
constexpr float FACE_HALF_WIDTH = 0.064f;
constexpr float SWINGS_FROM = 0.12f;
constexpr float TAIL_RADIUS = 0.0155f;

/// How far hair stays off the skin: just off it on the head, and on top of the clothes below the neck.
struct Clearance {
    float m_eyeHeight = 0.0f;
    float m_scale = 1.0f;
    float m_clothing = 0.0f;

    [[nodiscard]] float at(const Vec3& point) const {
        const float height = (point.y - m_eyeHeight) / m_scale;
        return LEAST_GAP + m_clothing * (1.0f - smoothstep(-0.20f, -0.15f, height));
    }
};

Vec3 mix(const Vec3& a, const Vec3& b, float t) {
    return a + (b - a) * t;
}

/// `value` turned to a unit vector, or `otherwise` when it has no direction.
Vec3 directionOr(const Vec3& value, const Vec3& otherwise) {
    return dot(value, value) > 1.0e-14f ? normalize(value) : otherwise;
}

/// The line through `path` cut into `count` points, evenly spaced from its start to `length` along it.
void resample(std::span<const Vec3> path, float length, std::uint32_t count, std::vector<Vec3>& out) {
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
        out.push_back(
            mix(path[segment], path[segment + 1], step > 0.0f ? std::min((wanted - passed) / step, 1.0f) : 0.0f));
    }
}

/// Grows the strands of one head.
class Comb final {
public:
    Comb(const DistanceField& skin, const CharacterRecipe& recipe, const Style& style, const Clearance& clearance) :
            m_skin(skin),
            m_recipe(recipe),
            m_style(style),
            m_clearance(clearance),
            m_eyeHeight(clearance.m_eyeHeight),
            m_scale(clearance.m_scale) {
        m_tie = Vec3{0.0f, m_eyeHeight + 0.052f * m_scale, -0.088f * m_scale};
        if (style.m_combing == Combing::TIED) {
            m_tie = pushedOut(m_tie, 0.012f * m_scale);
            growTail();
        }
    }

    [[nodiscard]] const Vec3& tie() const noexcept {
        return m_tie;
    }

    /// Grows a strand from `root` into `path` and gives its length; 0 when nothing grows.
    float grow(const HairRoot& root, std::uint32_t number, std::vector<Vec3>& path) const {
        path.clear();
        const float height = (root.m_position.y - m_eyeHeight) / m_scale;
        const float top = smoothstep(0.045f, 0.082f, height);
        const float behind = smoothstep(0.030f, -0.060f, root.m_position.z / m_scale);
        const float crown = 1.0f - m_style.m_shorterBehind * behind;
        const float worn = m_recipe.m_hairLength;
        const float side = root.m_position.x > m_style.m_parting * HEAD_HALF_WIDTH * m_scale ? 1.0f : -1.0f;
        const float full = side > 0.0f ? m_style.m_narrowSide : 1.0f;
        const float longest =
            (m_style.m_sides.at(worn) + (m_style.m_top.at(worn) - m_style.m_sides.at(worn)) * top * crown * full) *
            m_scale * (0.80f + 0.20f * root.m_length) * (1.0f - 0.12f * scatter(number, 1));
        if (longest < SHORTEST_STRAND) {
            return 0.0f;
        }
        const float cut = m_eyeHeight + (m_style.m_cut.at(worn) + 0.012f * scatterAround(number, 2) +
                                         0.05f * scatter(number, 3) * scatter(number, 4)) *
                                            m_scale;
        const float layer = full * (0.60f * smoothstep(-0.02f, HEAD_TOP, height) + 0.40f * scatter(number, 5));
        const float step = std::min(GROWTH_STEP * m_scale, longest / 4.0f);
        Vec3 point = root.m_position;
        Vec3 direction = normalize(root.m_direction + combed(root, point, side) * 0.35f);
        path.push_back(point);
        float passed = 0.0f;
        while (passed < longest) {
            const float comb = m_style.m_combStrength * std::exp(-passed / (m_style.m_combReach * m_scale));
            const float fall = m_style.m_weight * smoothstep(0.0f, 0.05f, passed);
            Vec3 pull = alongSkin(point, combed(root, point, side), m_style.m_lift * full) * comb + DOWN * fall;
            pull = pull + awayFromFace(point) * 60.0f + held(point, layer, passed) + besideShoulders(root, point);
            direction = normalize(direction + pull * step);
            Vec3 next = point + direction * step;
            const float tucked = m_style.m_tucked * smoothstep(0.085f, 0.030f, (next.y - m_eyeHeight) / m_scale);
            const float volume = m_style.m_volume * (1.0f - tucked) * smoothstep(0.0f, 0.045f, passed);
            const float off = m_clearance.at(next) + layer * volume * m_scale;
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
            if (strays(point)) {
                return 0.0f;
            }
            if (m_style.m_combing == Combing::TIED && length(m_tie - point) < 0.016f * m_scale) {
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
        const float height = (point.y - m_eyeHeight) / m_scale;
        const float volume = m_style.m_volume * (1.0f - m_style.m_tucked * smoothstep(0.085f, 0.030f, height));
        const SurfaceDistance near = m_skin.at(point);
        const float off = near.m_distance - (LEAST_GAP + layer * volume * m_scale);
        if (m_style.m_hold <= 0.0f || off <= 0.0f || near.m_distance > HOLD_REACH) {
            return {};
        }
        const float skull = smoothstep(-0.06f, 0.0f, height) * smoothstep(0.01f, 0.03f, passed);
        return near.m_outward * (-m_style.m_hold * skull * std::min(off / 0.006f, 1.0f));
    }

    /// The way the comb draws hair at `point`.
    [[nodiscard]] Vec3 combed(const HairRoot& root, const Vec3& point, float side) const {
        const float front = smoothstep(-0.02f, 0.10f, point.z / m_scale);
        const float height = (point.y - m_eyeHeight) / m_scale;
        switch (m_style.m_combing) {
            case Combing::OUTWARD:
                return normalize(root.m_normal + Vec3{0.0f, 0.25f, 0.0f});
            case Combing::FORWARD: {
                const float top = smoothstep(0.05f, 0.09f, height);
                const float lift = 0.55f * front * top;
                return normalize(mix(Vec3{0.0f, -0.8f, 0.35f}, Vec3{point.x * 3.0f / m_scale, lift, 0.9f}, top));
            }
            case Combing::PARTED: {
                const float top = smoothstep(0.03f, 0.085f, height);
                const float back = m_recipe.m_hairStyle == HairStyle::SIDE_PART
                                       ? 0.45f + 1.1f * smoothstep(0.055f, 0.095f, point.z / m_scale)
                                       : 0.55f * front;
                const float lift = m_recipe.m_hairStyle == HairStyle::SIDE_PART ? 0.42f * front * -side : 0.10f;
                const float ahead = smoothstep(-0.085f, 0.055f, point.z / m_scale);
                const Vec3 behind{point.x * 7.0f / m_scale, 0.0f, -1.0f};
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
        return point.y < m_eyeHeight - 0.09f * m_scale && std::abs(point.x) > WIDEST_FALL * m_scale;
    }

    /// Lets falling hair part at the shoulders: most of it lies on the back, the hair from the temples on the chest.
    [[nodiscard]] Vec3 besideShoulders(const HairRoot& root, const Vec3& point) const {
        const float height = (point.y - m_eyeHeight) / m_scale;
        if (m_style.m_cut.m_longest < -5.0f || height > -0.09f) {
            return {};
        }
        const float x = point.x / m_scale;
        const float close = 1.0f - smoothstep(0.012f, 0.035f, m_skin.at(point).m_distance);
        const float shoulders = close * smoothstep(0.03f, 0.07f, std::abs(x)) * smoothstep(-0.32f, -0.24f, height);
        const float outside = close * smoothstep(0.085f, 0.115f, std::abs(x));
        const float forward = root.m_position.z > 0.050f * m_scale ? 12.0f : -10.0f;
        return Vec3{(x > 0.0f ? -9.0f : 9.0f) * outside, 0.0f, forward * shoulders};
    }

    /// Keeps falling hair to the sides of the face.
    [[nodiscard]] Vec3 awayFromFace(const Vec3& point) const {
        const bool longHair = m_style.m_cut.m_longest > -5.0f;
        const float x = point.x / m_scale;
        const float height = (point.y - m_eyeHeight) / m_scale;
        if (!longHair || point.z < FACE_FRONT * 0.55f * m_scale || height > 0.075f || height < -0.13f) {
            return {};
        }
        const float inside = 1.0f - smoothstep(FACE_HALF_WIDTH * 0.75f, FACE_HALF_WIDTH * 1.25f, std::abs(x));
        const float side = x > m_style.m_parting * HEAD_HALF_WIDTH ? 1.0f : -1.0f;
        return Vec3{side, 0.0f, -0.55f} * inside;
    }

    void growTail() {
        Vec3 point = m_tie;
        Vec3 direction = normalize(Vec3{0.0f, 0.25f, -1.0f});
        const float step = GROWTH_STEP * m_scale;
        m_tail.push_back(point);
        for (int index = 0; index < 90; ++index) {
            const float passed = step * static_cast<float>(index);
            direction = normalize(direction + DOWN * (step * 34.0f));
            Vec3 next = pushedOut(point + direction * step, 0.024f * smoothstep(0.0f, 0.05f, passed) * m_scale);
            direction = directionOr(next - point, direction);
            point = point + direction * step;
            m_tail.push_back(point);
        }
    }

    /// Continues `path` down the tail, up to `longest` metres from the tie, and gives the length added.
    float followTail(std::uint32_t number, std::vector<Vec3>& path, float longest) const {
        const float turn = scatter(number, 6) * 2.0f * PI;
        const float reach = std::sqrt(scatter(number, 7)) * TAIL_RADIUS * m_scale;
        const float whole = longest * (0.80f + 0.20f * scatter(number, 8)) - 0.12f * m_scale;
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
    const CharacterRecipe& m_recipe;
    const Style& m_style;
    Clearance m_clearance{};
    float m_eyeHeight = 0.0f;
    float m_scale = 1.0f;
    Vec3 m_tie{};
    std::vector<Vec3> m_tail;
};

/// Draws the strands towards the locks they belong to: each strand to the closest of the first `count` strands.
std::vector<std::uint32_t> gather(
    Strands& strands,
    std::span<const HairRoot> roots,
    std::span<const float> lengths,
    const Style& style,
    std::uint32_t points) {
    const std::size_t count = std::min<std::size_t>(style.m_locks, strands.count());
    std::vector<std::uint32_t> locks(strands.count(), 0);
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const Vec3 root = roots[strands.m_roots[index]].m_position;
        const Vec3 tip = strands.m_points[strands.m_starts[index + 1] - 1];
        float best = std::numeric_limits<float>::max();
        for (std::size_t lock = 0; lock < count; ++lock) {
            const Vec3 apart = roots[strands.m_roots[lock]].m_position - root;
            const float close = dot(apart, apart);
            if (close >= best) {
                continue;
            }
            const Vec3 tips = strands.m_points[strands.m_starts[lock + 1] - 1] - tip;
            const float distance = close + dot(tips, tips) * 0.12f;
            if (distance < best) {
                best = distance;
                locks[index] = static_cast<std::uint32_t>(lock);
            }
        }
    }
    const std::vector<Vec3> before = strands.m_points;
    for (std::size_t index = count; index < strands.count(); ++index) {
        const std::uint32_t own = strands.m_starts[index];
        const std::uint32_t of = strands.m_starts[locks[index]];
        const float amount = style.m_gather * (0.55f + 0.45f * scatter(static_cast<std::uint32_t>(index), 11));
        const float scaled = lengths[index] / std::max(lengths[locks[index]], SHORTEST_STRAND);
        for (std::uint32_t point = 1; point < points; ++point) {
            const float share = static_cast<float>(point) / static_cast<float>(points - 1);
            const float beside = std::min(static_cast<float>(point) * scaled, static_cast<float>(points - 1));
            const std::uint32_t next = std::min(static_cast<std::uint32_t>(beside), points - 2);
            const Vec3 centre = mix(before[of + next], before[of + next + 1], beside - static_cast<float>(next));
            const Vec3 apart = centre - before[own + point];
            const float reach = 1.0f - smoothstep(0.02f, 0.06f, length(apart));
            strands.m_points[own + point] =
                before[own + point] + apart * (amount * reach * smoothstep(0.05f, 0.75f, share));
        }
    }
    return locks;
}

/// Waves or curls the strands, together within a lock, and lets single strands stray.
void curl(
    Strands& strands,
    std::span<const std::uint32_t> locks,
    std::span<const float> lengths,
    const Style& style,
    std::uint32_t points,
    float scale) {
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const std::uint32_t number = static_cast<std::uint32_t>(index);
        const std::uint32_t lock = locks[index];
        const std::uint32_t start = strands.m_starts[index];
        const float ofLock = style.m_coils ? 1.0f : 0.20f;
        const float own = style.m_coils ? 0.22f : 0.06f;
        const float phase = (ofLock * scatter(lock, 12) + own * scatter(number, 13)) * 2.0f * PI;
        const float radius =
            style.m_curlRadius * scale * (0.70f + 0.45f * scatter(lock, 14) + 0.20f * scatter(number, 15));
        const float pitch = style.m_curlPitch * scale * (0.85f + 0.35f * ofLock * scatter(lock, 16));
        const float strayA = scatterAround(number, 17) * style.m_stray * scale;
        const float strayB = scatterAround(number, 18) * style.m_stray * scale;
        const float bend = 1.5f + 2.5f * scatter(number, 19);
        const std::span<const Vec3> grown = std::span(strands.m_points).subspan(start, points);
        const std::vector<Vec3> line(grown.begin(), grown.end());
        for (std::uint32_t point = 1; point < points; ++point) {
            const Vec3 along = directionOr(line[std::min(point + 1, points - 1)] - line[point - 1], DOWN);
            const Vec3 across = directionOr(cross(along, Vec3{0.0f, 0.0f, 1.0f}), Vec3{1.0f, 0.0f, 0.0f});
            const Vec3 up = cross(across, along);
            const float share = static_cast<float>(point) / static_cast<float>(points - 1);
            const float passed = lengths[index] * share;
            const float turn = phase + passed / pitch * 2.0f * PI;
            const float grown = radius * smoothstep(0.0f, style.m_coils ? 0.02f : 0.12f, passed / scale);
            const float sideways = style.m_coils ? std::cos(turn) : std::sin(turn);
            const float upwards = style.m_coils ? std::sin(turn) : 0.35f * std::sin(turn * 0.5f + phase);
            const float away = share * share;
            strands.m_points[start + point] =
                line[point] + (across * sideways + up * upwards) * grown +
                (across * strayA * std::cos(share * bend) + up * strayB * std::sin(share * bend + 1.0f)) * away;
        }
    }
}

/// Takes kinks out of the strands, leaving their roots and tips in place.
void smooth(Strands& strands) {
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const std::uint32_t start = strands.m_starts[index];
        const std::uint32_t end = strands.m_starts[index + 1];
        Vec3 before = strands.m_points[start];
        for (std::uint32_t point = start + 1; point + 1 < end; ++point) {
            const Vec3 own = strands.m_points[point];
            strands.m_points[point] = own * 0.5f + (before + strands.m_points[point + 1]) * 0.25f;
            before = own;
        }
    }
}

void keepOut(Strands& strands, const DistanceField& skin, const Clearance& clearance) {
    for (std::size_t index = 0; index < strands.count(); ++index) {
        for (std::uint32_t point = strands.m_starts[index] + 1; point < strands.m_starts[index + 1]; ++point) {
            const SurfaceDistance near = skin.at(strands.m_points[point]);
            const float gap = clearance.at(strands.m_points[point]);
            if (near.m_distance < gap) {
                strands.m_points[point] = strands.m_points[point] + near.m_outward * (gap - near.m_distance);
            }
        }
    }
}

/// How short hair of a group grows.
struct ShortStyle {
    float m_length = 0.01f;
    std::uint32_t m_points = 4;
    float m_width = 0.0001f;
    /// How strongly the hair turns down, along the skin and towards its lock's direction, per metre.
    float m_weight = 0.0f;
    float m_lies = 0.0f;
    float m_gap = 0.0003f;
    float m_stray = 0.0f;
};

}  // namespace

ScalpGroom combScalp(
    std::span<const HairRoot> roots,
    const DistanceField& skin,
    const CharacterRecipe& recipe,
    float eyeHeight,
    float scale,
    float clothing) {
    const Style style = styleOf(recipe.m_hairStyle);
    ScalpGroom groom;
    groom.m_roughness = style.m_roughness;
    groom.m_strands.m_width = style.m_width * std::sqrt(scale);
    const auto most = static_cast<std::size_t>(
        static_cast<float>(roots.size()) * style.m_share * (0.35f + 0.65f * recipe.m_hairDensity));
    if (most == 0) {
        return groom;
    }
    const Clearance clearance{.m_eyeHeight = eyeHeight, .m_scale = scale, .m_clothing = clothing};
    const Comb comb(skin, recipe, style, clearance);
    const std::uint32_t points = style.m_points;
    std::vector<Vec3> path;
    std::vector<float> lengths;
    for (std::uint32_t index = 0; index < roots.size() && groom.m_strands.count() < most; ++index) {
        if (roots[index].m_threshold < recipe.m_recession) {
            continue;
        }
        const float length = comb.grow(roots[index], index, path);
        if (length < SHORTEST_STRAND || path.size() < 2) {
            continue;
        }
        resample(path, length, points, groom.m_strands.m_points);
        groom.m_strands.m_starts.push_back(static_cast<std::uint32_t>(groom.m_strands.m_points.size()));
        groom.m_strands.m_roots.push_back(index);
        lengths.push_back(length);
    }
    const std::vector<std::uint32_t> locks = gather(groom.m_strands, roots, lengths, style, points);
    groom.m_centres = groom.m_strands.m_points;
    curl(groom.m_strands, locks, lengths, style, points, scale);
    keepOut(groom.m_strands, skin, clearance);
    if (!style.m_coils && points >= SMOOTHED_FROM) {
        smooth(groom.m_strands);
        smooth(groom.m_strands);
    }
    const float longest = lengths.empty() ? 0.0f : *std::ranges::max_element(lengths);
    groom.m_handling.m_swings = longest > SWINGS_FROM * scale && recipe.m_hairStyle != HairStyle::AFRO;
    groom.m_handling.m_stiffness = style.m_stiffness;
    if (style.m_combing == Combing::TIED) {
        groom.m_handling.m_tie = comb.tie();
    }
    return groom;
}

bool beardGrows(BeardStyle style, float threshold) noexcept {
    constexpr float MOUSTACHE = 0.15f;
    constexpr float CHIN = 0.35f;
    constexpr float JAW = 0.45f;
    constexpr float CHEEK = 0.65f;
    switch (style) {
        case BeardStyle::MOUSTACHE:
            return threshold < MOUSTACHE;
        case BeardStyle::GOATEE:
            return threshold < CHIN;
        case BeardStyle::STUBBLE:
        case BeardStyle::FULL:
            return true;
        case BeardStyle::SHORT:
            return threshold < CHEEK || threshold > JAW;
        case BeardStyle::SHAVEN:
        case BeardStyle::COUNT:
            break;
    }
    return false;
}

Strands growShortHair(
    HairGroup group,
    std::span<const HairRoot> roots,
    const DistanceField& skin,
    const CharacterRecipe& recipe,
    float scale,
    const std::vector<bool>& covered) {
    ShortStyle style;
    switch (group) {
        case HairGroup::BROW:
            style = {
                .m_length = 0.0060f + 0.0046f * recipe.m_browThickness,
                .m_points = 4,
                .m_width = 0.000085f + 0.00007f * recipe.m_browThickness,
                .m_lies = 95.0f,
                .m_gap = 0.0004f,
                .m_stray = 0.0005f};
            break;
        case HairGroup::LASH:
            style = {
                .m_length = 0.0058f + 0.0062f * recipe.m_lashLength,
                .m_points = 6,
                .m_width = 0.000105f,
                .m_weight = -95.0f,
                .m_gap = 0.0f,
                .m_stray = 0.0007f};
            break;
        case HairGroup::BEARD: {
            const float longest = recipe.m_beardStyle == BeardStyle::FULL ? 0.022f + 0.055f * recipe.m_beardLength
                                  : recipe.m_beardStyle == BeardStyle::STUBBLE
                                      ? 0.0008f + 0.0024f * recipe.m_beardLength
                                      : 0.005f + 0.014f * recipe.m_beardLength;
            style = {
                .m_length = longest,
                .m_points = longest > 0.02f ? 9u : (longest > 0.004f ? 5u : 2u),
                .m_width = 0.00016f,
                .m_weight = 22.0f,
                .m_lies = 25.0f,
                .m_gap = 0.0006f,
                .m_stray = 0.10f * longest};
            break;
        }
        case HairGroup::BODY:
            style = {
                .m_length = 0.010f + 0.018f * recipe.m_bodyHair,
                .m_points = 5,
                .m_width = 0.000085f,
                .m_weight = 14.0f,
                .m_lies = 40.0f,
                .m_gap = 0.0006f,
                .m_stray = 0.0022f};
            break;
        case HairGroup::SCALP:
        case HairGroup::COUNT:
            return {};
    }
    Strands strands;
    strands.m_width = style.m_width;
    for (std::uint32_t index = 0; index < roots.size(); ++index) {
        const HairRoot& root = roots[index];
        const bool grows = group == HairGroup::BEARD  ? beardGrows(recipe.m_beardStyle, root.m_threshold)
                           : group == HairGroup::BODY ? root.m_threshold <= recipe.m_bodyHair
                           : group == HairGroup::BROW ? scatter(index, 21) < 0.60f + 0.40f * recipe.m_browThickness
                                                      : true;
        if (!grows || covered[root.m_vertex]) {
            continue;
        }
        const float length = style.m_length * root.m_length * scale * (0.82f + 0.18f * scatter(index, 22));
        const float step = length / static_cast<float>(style.m_points - 1);
        const Vec3 stray{scatterAround(index, 23), scatterAround(index, 24), scatterAround(index, 25)};
        Vec3 point = root.m_position - root.m_normal * 0.0003f;
        Vec3 direction = root.m_direction;
        strands.m_points.push_back(point);
        for (std::uint32_t at = 1; at < style.m_points; ++at) {
            const Vec3 flat = direction - root.m_normal * dot(direction, root.m_normal);
            const float upwards = root.m_threshold > 0.5f && group == HairGroup::LASH ? -0.45f : 1.0f;
            direction = normalize(
                direction + DOWN * (style.m_weight * upwards * step) +
                directionOr(flat, direction) * (style.m_lies * step) + stray * (style.m_stray / length * 0.6f));
            point = point + direction * step;
            if (group != HairGroup::LASH) {
                const SurfaceDistance near = skin.at(point);
                if (near.m_distance < style.m_gap) {
                    point = point + near.m_outward * (style.m_gap - near.m_distance);
                }
            }
            strands.m_points.push_back(point);
        }
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
        strands.m_roots.push_back(index);
    }
    return strands;
}

}  // namespace MakersDozen::Creator
