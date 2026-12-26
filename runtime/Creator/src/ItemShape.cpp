#include "MakersDozen/Creator/ItemShape.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "Easing.h"
#include "Turns.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Vec3;

/// The share of the way open at which a loop is off the hand, and from which on it falls to where it hangs.
constexpr float OFF = 0.72f;
constexpr float FALLS_FROM = 0.60f;
/// How wide a loop is on the shoulder and at the hand, compared with how it is worn.
constexpr float AT_SHOULDER = 0.70f;
constexpr float AT_HAND = 0.42f;
/// How far beyond the palm a loop leaves the hand, in lengths of the way from the wrist to the palm.
constexpr float BEYOND = 3.0f;
/// The share of the greatest move from closed to open from which on a point goes all along with its loop.
constexpr float ALL_ALONG = 0.55f;

/// The line a loop goes along, from its middle over the arm to beyond the hand.
class Way final {
public:
    Way(const Vec3& from, const ArmLine& arm) :
            m_places{from, arm[0], arm[1], arm[2], arm[2] + (arm[3] - arm[2]) * BEYOND} {
        for (std::size_t at = 1; at < m_places.size(); ++at) {
            m_runs[at] = m_runs[at - 1] + length(m_places[at] - m_places[at - 1]);
        }
    }

    [[nodiscard]] Vec3 at(float share) const {
        const auto [piece, along] = pieceAt(share);
        return m_places[piece] + (m_places[piece + 1] - m_places[piece]) * along;
    }

    /// The direction of the line at `share`, which turns evenly from the middle of one piece to that of the next.
    [[nodiscard]] Vec3 ahead(float share) const {
        const auto [piece, along] = pieceAt(share);
        const std::size_t other = along < 0.5f ? std::max<std::size_t>(piece, 1) - 1 : std::min(piece + 1, LAST);
        return normalize(way(piece) + (way(other) - way(piece)) * std::abs(along - 0.5f));
    }

    /// The share of the line at which the arm begins.
    [[nodiscard]] float shoulder() const {
        return m_runs[1] / std::max(m_runs.back(), 1.0e-6f);
    }

private:
    static constexpr std::size_t LAST = 3;

    [[nodiscard]] std::pair<std::size_t, float> pieceAt(float share) const {
        const float run = std::clamp(share, 0.0f, 1.0f) * m_runs.back();
        std::size_t piece = 0;
        while (piece < LAST && run > m_runs[piece + 1]) {
            ++piece;
        }
        return {piece, (run - m_runs[piece]) / std::max(m_runs[piece + 1] - m_runs[piece], 1.0e-6f)};
    }

    [[nodiscard]] Vec3 way(std::size_t piece) const {
        return normalize(m_places[piece + 1] - m_places[piece]);
    }

    std::array<Vec3, LAST + 2> m_places;
    std::array<float, LAST + 2> m_runs{};
};

void blend(std::vector<Vec3>& from, const std::vector<Vec3>& closed, const std::vector<Vec3>& opened, float share) {
    for (std::size_t at = 0; at < from.size(); ++at) {
        from[at] = from[at] + (opened[at] - closed[at]) * share;
    }
}

}  // namespace

ItemShape::ItemShape(ItemSurface closed, std::array<ItemSurface, OPENING_COUNT> opened) :
        m_closed(std::move(closed)), m_opened(std::move(opened)) {
    for (const Opening opening : {Opening::LEFT, Opening::RIGHT}) {
        const std::vector<Vec3>& places = m_opened[static_cast<std::size_t>(opening)].m_positions;
        if (places.empty()) {
            continue;
        }
        Loop& loop = m_loops[static_cast<std::size_t>(opening)];
        loop.m_shares.resize(places.size());
        std::ranges::transform(
            places, m_closed.m_positions, loop.m_shares.begin(), [](const Vec3& to, const Vec3& from) {
                return length(to - from);
            });
        const float most = std::max(std::ranges::max(loop.m_shares), 1.0e-6f);
        float whole = 0.0f;
        for (std::size_t at = 0; at < places.size(); ++at) {
            loop.m_shares[at] = smoothstep(0.0f, ALL_ALONG * most, loop.m_shares[at]);
            loop.m_middle += m_closed.m_positions[at] * loop.m_shares[at];
            whole += loop.m_shares[at];
        }
        loop.m_middle = loop.m_middle * (1.0f / std::max(whole, 1.0e-6f));
    }
}

const ItemSurface& ItemShape::closed() const noexcept {
    return m_closed;
}

bool ItemShape::opens(Opening opening) const noexcept {
    return !m_opened[static_cast<std::size_t>(opening)].m_positions.empty();
}

void ItemShape::slide(ItemSurface& surface, const Loop& loop, float share, const ArmLine& arm) const {
    const Way way(loop.m_middle, arm);
    const Quat turn = turnBetween(way.ahead(0.0f), way.ahead(share));
    const float shoulder = way.shoulder();
    const float width = share < shoulder ? std::lerp(1.0f, AT_SHOULDER, smoothstep(0.0f, shoulder, share))
                                         : std::lerp(AT_SHOULDER, AT_HAND, smoothstep(shoulder, 1.0f, share));
    const Vec3 middle = way.at(share);
    for (std::size_t at = 0; at < surface.m_positions.size(); ++at) {
        const float along = loop.m_shares[at];
        if (along <= 0.0f) {
            continue;
        }
        Vec3& place = surface.m_positions[at];
        const Vec3 there = middle + rotate(turn, (place - loop.m_middle) * width);
        const Quat turned = slerp(Quat::identity(), turn, along);
        place = place + (there - place) * along;
        surface.m_normals[at] = rotate(turned, surface.m_normals[at]);
        if (!surface.m_tangents.empty()) {
            surface.m_tangents[at] = rotate(turned, surface.m_tangents[at]);
        }
    }
}

void ItemShape::open(ItemSurface& surface, const OpenShares& shares, const std::optional<std::array<ArmLine, 2>>& arms)
    const {
    for (const Opening opening : {Opening::WHOLE, Opening::LEFT, Opening::RIGHT}) {
        const auto which = static_cast<std::size_t>(opening);
        const float share = shares[which];
        if (share <= 0.0f || !opens(opening)) {
            continue;
        }
        const bool isLoop = opening != Opening::WHOLE && arms.has_value();
        const ItemSurface& opened = m_opened[which];
        if (!isLoop) {
            blend(surface.m_positions, m_closed.m_positions, opened.m_positions, share);
            blend(surface.m_normals, m_closed.m_normals, opened.m_normals, share);
            blend(surface.m_tangents, m_closed.m_tangents, opened.m_tangents, share);
            continue;
        }
        const Loop& loop = m_loops[which];
        slide(surface, loop, std::min(share / OFF, 1.0f), (*arms)[opening == Opening::LEFT ? 0 : 1]);
        const float falls = smoothstep(FALLS_FROM, 1.0f, share);
        for (std::size_t at = 0; at < surface.m_positions.size(); ++at) {
            const float gone = loop.m_shares[at] > 0.0f ? falls : 0.0f;
            surface.m_positions[at] =
                surface.m_positions[at] + (opened.m_positions[at] - surface.m_positions[at]) * gone;
            surface.m_normals[at] = surface.m_normals[at] + (opened.m_normals[at] - surface.m_normals[at]) * gone;
            if (!surface.m_tangents.empty()) {
                surface.m_tangents[at] =
                    surface.m_tangents[at] + (opened.m_tangents[at] - surface.m_tangents[at]) * gone;
            }
        }
    }
}

}  // namespace MakersDozen::Creator
