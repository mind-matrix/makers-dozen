#include "MakersDozen/Creator/ShortHair.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr float MOUSTACHE = 0.15f;
constexpr float CHIN = 0.35f;
constexpr float JAW = 0.45f;
constexpr float CHEEK = 0.65f;
constexpr Vec3 DOWN{0.0f, -1.0f, 0.0f};
/// So many lashes next to each other lean together, and this is how much of the way to the middle of them their tips
/// go.
constexpr std::uint32_t LASHES_TOGETHER = 4;
constexpr float LASHES_LEAN = 0.72f;

/// `value` turned to a unit vector, or `otherwise` when it has no direction.
Vec3 directionOr(const Vec3& value, const Vec3& otherwise) {
    return dot(value, value) > 1.0e-14f ? normalize(value) : otherwise;
}

/// The middle of the lashes that lean together with that of `roots` at `index`.
Vec3 middleOfLashes(std::span<const HairRoot> roots, std::uint32_t index) {
    const std::uint32_t first = index - index % LASHES_TOGETHER;
    const auto end = std::min(first + LASHES_TOGETHER, static_cast<std::uint32_t>(roots.size()));
    Vec3 sum;
    for (std::uint32_t at = first; at < end; ++at) {
        sum = sum + roots[at].m_position;
    }
    return sum / static_cast<float>(end - first);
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

bool beardGrows(BeardStyle style, float threshold) noexcept {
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
    const SkinDistanceInterface* skin,
    const CharacterRecipe& recipe,
    float scale,
    const std::vector<bool>& covered) {
    ShortStyle style;
    switch (group) {
        case HairGroup::BROW:
            style = {
                .m_length = 0.0060f + 0.0046f * recipe.m_browThickness,
                .m_points = 4,
                .m_width = 0.00010f + 0.00008f * recipe.m_browThickness,
                .m_lies = 95.0f,
                .m_gap = 0.0004f,
                .m_stray = 0.0005f};
            break;
        case HairGroup::LASH:
            style = {
                .m_length = 0.0064f + 0.0062f * recipe.m_lashLength,
                .m_points = 6,
                .m_width = 0.00018f,
                .m_weight = -85.0f,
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
        const Vec3 lean = group == HairGroup::LASH ? (middleOfLashes(roots, index) - root.m_position) *
                                                         (LASHES_LEAN * (0.6f + 0.4f * stray.x))
                                                   : Vec3{};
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
            if (skin != nullptr && group != HairGroup::LASH) {
                const SurfaceDistance near = skin->at(point);
                if (near.m_distance < style.m_gap) {
                    point = point + near.m_outward * (style.m_gap - near.m_distance);
                }
            }
            const float share = static_cast<float>(at) / static_cast<float>(style.m_points - 1);
            strands.m_points.push_back(point + lean * (share * (2.0f - share)));
        }
        strands.m_starts.push_back(static_cast<std::uint32_t>(strands.m_points.size()));
        strands.m_roots.push_back(index);
    }
    return strands;
}

}  // namespace MakersDozen::Creator
