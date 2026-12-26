#include "MakersDozen/Creator/OutfitCover.h"

#include <algorithm>
#include <array>
#include <utility>

namespace MakersDozen::Creator {

namespace {

/// How many triangles inwards from the edge of a garment what lies under it is still seen.
constexpr int HEM_RINGS = 9;
/// How many triangles outwards from the edges of the clothes the skin still counts as lying under them.
constexpr int EDGE_RINGS = 2;

/// How far behind its place cloth well inside of others is drawn.
struct LayerDepth {
    int m_layer = 0;
    float m_behind = 0.0f;
};

constexpr int numberOf(ClothLayer layer) {
    return static_cast<int>(layer);
}

constexpr std::array<LayerDepth, 6> LAYER_DEPTHS{{
    {numberOf(ClothLayer::SKIN), 0.9f},
    {numberOf(ClothLayer::SHOES), 0.82f},
    {numberOf(ClothLayer::BOTTOM), 0.75f},
    {numberOf(ClothLayer::TOP), 0.4f},
    {numberOf(ClothLayer::OUTER), 0.15f},
    {numberOf(ClothLayer::OVER), 0.05f},
}};

/// How far behind its place cloth of the layer `layer` is drawn well inside of others.
float layerDepth(int layer) {
    const auto above =
        std::ranges::find_if(LAYER_DEPTHS, [&](const LayerDepth& depth) { return depth.m_layer >= layer; });
    if (above == LAYER_DEPTHS.begin() || above == LAYER_DEPTHS.end()) {
        return above == LAYER_DEPTHS.begin() ? LAYER_DEPTHS.front().m_behind : LAYER_DEPTHS.back().m_behind;
    }
    const LayerDepth& below = *std::prev(above);
    const float share = static_cast<float>(layer - below.m_layer) / static_cast<float>(above->m_layer - below.m_layer);
    return below.m_behind + (above->m_behind - below.m_behind) * share;
}

}  // namespace

OutfitCover::OutfitCover(const SurfaceRings& rings, std::vector<Cloth> outfit) :
        m_rings(rings), m_outfit(std::move(outfit)) {
    for (const Cloth& cloth : m_outfit) {
        m_depths.push_back(m_rings.depths(cloth.m_under, HEM_RINGS));
    }
}

std::vector<float> OutfitCover::behind(std::size_t first, int layer) const {
    std::vector<float> behind(m_outfit.empty() ? 0 : m_outfit.front().m_under.size());
    for (std::size_t over = first; over < m_outfit.size(); ++over) {
        std::ranges::transform(
            behind, m_depths[over], behind.begin(), [](float one, float other) { return std::max(one, other); });
    }
    const float share = layerDepth(layer);
    std::ranges::for_each(behind, [&](float& depth) { depth *= share; });
    return behind;
}

std::vector<bool> OutfitCover::hidden(std::size_t first) const {
    std::vector<bool> hidden(m_outfit.empty() ? 0 : m_outfit.front().m_under.size());
    for (std::size_t over = first; over < m_outfit.size(); ++over) {
        std::vector<bool> inside = m_outfit[over].m_under;
        m_rings.shrink(inside, HEM_RINGS);
        for (std::size_t point = 0; point < hidden.size(); ++point) {
            hidden[point] = hidden[point] || inside[point];
        }
    }
    return hidden;
}

std::vector<float> OutfitCover::skinBehind() const {
    std::vector<float> deeper(m_outfit.empty() ? 0 : m_outfit.front().m_under.size());
    std::vector<bool> covered(deeper.size());
    for (std::size_t index = 0; index < m_outfit.size(); ++index) {
        const Cloth& cloth = m_outfit[index];
        for (std::size_t point = 0; point < covered.size(); ++point) {
            covered[point] = covered[point] || cloth.m_under[point];
        }
        if (cloth.m_isStiff || index + 1 == m_outfit.size()) {
            continue;
        }
        std::vector<bool> around = cloth.m_under;
        grow(around, HEM_RINGS);
        const std::vector<float> depths = m_rings.depths(around, HEM_RINGS);
        const std::vector<float> behind = this->behind(index + 1, cloth.m_wear.m_layer);
        for (std::size_t point = 0; point < deeper.size(); ++point) {
            deeper[point] = std::max(deeper[point], depths[point] * behind[point]);
        }
    }
    grow(covered, EDGE_RINGS);
    for (std::size_t point = 0; point < deeper.size(); ++point) {
        deeper[point] = covered[point] ? std::min(SKIN_BEHIND + deeper[point], 1.0f) : 0.0f;
    }
    return deeper;
}

void OutfitCover::grow(std::vector<bool>& chosen, int rings) const {
    chosen.flip();
    m_rings.shrink(chosen, rings);
    chosen.flip();
}

}  // namespace MakersDozen::Creator
