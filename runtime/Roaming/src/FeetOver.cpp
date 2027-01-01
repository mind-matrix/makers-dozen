#include "FeetOver.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace MakersDozen::Roaming {

namespace {

/// How far a foot reaches from its ankle, in metres.
constexpr float TOES = 0.22f;
constexpr float HEEL = 0.08f;
/// Over how many frames before and after something a foot rises and sinks.
constexpr int EASES = 4;
/// How high a leg has a foot, in metres, that is free to go higher.
constexpr float SWINGS_FROM = 0.08f;
/// Under how high a leg has a foot, in metres, that still stands.
constexpr float STANDS_UNDER = 0.02f;
/// How deep toes are in something, in metres, when they are moved all of the way out of it.
constexpr float TOUCHES = 0.02f;
/// Within how many metres of the height that it needs a foot that comes down on it is caught, or let go upwards.
constexpr float MEETS_WITHIN = 0.08f;

/// The higher of `a` and `b`, without an edge where one gets higher than the other.
float smoothMax(float a, float b) {
    const float apart = std::max(MEETS_WITHIN - std::abs(a - b), 0.0f);
    return std::max(a, b) + 0.25f * apart * apart / MEETS_WITHIN;
}

/// `flags` as shares, which rise and sink over `EASES` frames before and after where they change.
std::vector<float> softened(const std::vector<bool>& flags) {
    const int count = static_cast<int>(flags.size());
    std::vector<float> shares(flags.size());
    for (int frame = 0; frame < count; ++frame) {
        float sum = 0.0f;
        float weights = 0.0f;
        for (int near = -EASES; near <= EASES; ++near) {
            const float share = static_cast<float>(near) / static_cast<float>(EASES + 1);
            const float weight = 1.0f + std::cos(share * std::numbers::pi_v<float>);
            sum += flags[static_cast<std::size_t>(std::clamp(frame + near, 0, count - 1))] ? weight : 0.0f;
            weights += weight;
        }
        shares[static_cast<std::size_t>(frame)] = sum / weights;
    }
    return shares;
}

}  // namespace

std::vector<float> liftsOver(std::span<const FootMoment> moments, const Hindrance& hindrance, float most) {
    const int count = static_cast<int>(moments.size());
    std::vector<bool> isNear(moments.size());
    for (int frame = 0; frame < count; ++frame) {
        for (int near = -EASES; near <= EASES; ++near) {
            const float ankle = moments[static_cast<std::size_t>(std::clamp(frame + near, 0, count - 1))].m_ahead;
            const bool isOver = ankle + TOES > hindrance.m_front && ankle - HEEL < hindrance.m_back;
            isNear[static_cast<std::size_t>(frame)] = isNear[static_cast<std::size_t>(frame)] || isOver;
        }
    }
    std::vector<float> lifts = softened(isNear);
    for (std::size_t frame = 0; frame < moments.size(); ++frame) {
        const float lacks = hindrance.m_top * lifts[frame] - moments[frame].m_height;
        const float free = std::clamp(moments[frame].m_lift / SWINGS_FROM, 0.0f, 1.0f);
        const float can = std::max(std::min(moments[frame].m_most - moments[frame].m_height, most), 0.0f);
        lifts[frame] = std::min(smoothMax(lacks, 0.0f), can) * free * free * (3.0f - 2.0f * free);
    }
    return lifts;
}

std::vector<FootPush> aroundEdge(std::span<const FootMoment> moments, const Hindrance& hindrance) {
    const auto beyondFront = [&](const FootMoment& moment) {
        return moment.m_ahead + moment.m_toesAhead - hindrance.m_front;
    };
    const auto belowTop = [&](const FootMoment& moment) {
        return hindrance.m_top - moment.m_height - moment.m_toesHigher;
    };
    std::vector<bool> isOver;
    for (const FootMoment& moment : moments) {
        isOver.push_back(beyondFront(moment) > belowTop(moment));
    }
    const std::vector<float> over = softened(isOver);
    std::vector<FootPush> pushes;
    for (std::size_t frame = 0; frame < moments.size(); ++frame) {
        const float beyond = std::max(beyondFront(moments[frame]), 0.0f);
        const float below = std::max(belowTop(moments[frame]), 0.0f);
        const float back = std::min(2.0f - 2.0f * over[frame], 1.0f) * std::min(below / TOUCHES, 1.0f);
        const float up = std::min(2.0f * over[frame], 1.0f) * std::min(beyond / TOUCHES, 1.0f);
        pushes.push_back({.m_ahead = -back * beyond, .m_higher = up * below});
    }
    return pushes;
}

std::vector<FootMoment> pushedOff(std::span<const FootMoment> moments, std::size_t leaves, std::size_t lands) {
    std::vector<FootMoment> later(moments.begin(), moments.end());
    std::size_t stood = std::min(leaves, lands);
    while (stood > 0 && moments[stood].m_lift > STANDS_UNDER) {
        --stood;
    }
    for (std::size_t frame = stood; frame < lands; ++frame) {
        const float gone =
            frame <= leaves ? 0.0f : static_cast<float>(frame - leaves) / static_cast<float>(lands - leaves);
        const float at = std::lerp(static_cast<float>(stood), static_cast<float>(lands), gone);
        const auto before = static_cast<std::size_t>(at);
        const FootMoment& from = moments[before];
        const FootMoment& to = moments[std::min(before + 1, moments.size() - 1)];
        const float share = at - static_cast<float>(before);
        later[frame] = {
            .m_ahead = std::lerp(from.m_ahead, to.m_ahead, share),
            .m_height = std::lerp(from.m_height, to.m_height, share),
            .m_lift = std::lerp(from.m_lift, to.m_lift, share),
            .m_most = later[frame].m_most};
    }
    return later;
}

std::vector<float> sharesBeyond(std::span<const FootMoment> moments, float edge) {
    std::vector<bool> isBeyond;
    bool hasSwung = false;
    for (const FootMoment& moment : moments) {
        hasSwung = hasSwung || (moment.m_ahead > edge && moment.m_lift > SWINGS_FROM);
        isBeyond.push_back(hasSwung);
    }
    return softened(isBeyond);
}

}  // namespace MakersDozen::Roaming
