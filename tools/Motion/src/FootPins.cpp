#include "FootPins.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Vec3d;

/// Below about this difference in height, in metres, both ends of a foot count as on the ground.
constexpr double EVEN = 0.005;

[[nodiscard]] double directionOf(const Vec3d& foot) {
    return std::atan2(foot.x, foot.z);
}

[[nodiscard]] double wrapped(double angle) {
    return std::remainder(angle, 2.0 * std::numbers::pi);
}

[[nodiscard]] Vec3d turned(const Vec3d& foot, double turn) {
    return {
        foot.x * std::cos(turn) + foot.z * std::sin(turn), foot.y, foot.z * std::cos(turn) - foot.x * std::sin(turn)};
}

/// `changes` with those beside the frames that have none faded over `ramp` frames into these.
template <typename T>
[[nodiscard]] std::vector<T> faded(const std::vector<std::optional<T>>& changes, std::size_t ramp) {
    std::vector<T> all;
    for (std::size_t frame = 0; frame < changes.size(); ++frame) {
        T change = changes[frame].value_or(T{});
        for (std::size_t distance = 1; distance <= ramp && !changes[frame]; ++distance) {
            const bool isAfter = frame >= distance && changes[frame - distance];
            const bool isBefore = frame + distance < changes.size() && changes[frame + distance];
            if (isAfter || isBefore) {
                const double left = 1.0 - static_cast<double>(distance) / static_cast<double>(ramp + 1);
                change = *changes[isAfter ? frame - distance : frame + distance] * left;
                break;
            }
        }
        all.push_back(change);
    }
    return all;
}

/// The stretches `[first, last)` in which both the heel and the toe of `track` touch the ground.
[[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> flatStretches(const FootTrack& track) {
    std::vector<std::pair<std::size_t, std::size_t>> stretches;
    for (std::size_t frame = 0; frame < track.m_ankles.size(); ++frame) {
        if (!track.m_heelTouches[frame] || !track.m_toeTouches[frame]) {
            continue;
        }
        if (stretches.empty() || stretches.back().second != frame) {
            stretches.emplace_back(frame, frame);
        }
        ++stretches.back().second;
    }
    return stretches;
}

/// The turns that give the foot one direction in each stretch of `flat`.
[[nodiscard]] std::vector<std::optional<double>> steadyingTurns(
    const std::vector<Vec3d>& feet,
    const std::vector<std::pair<std::size_t, std::size_t>>& flat) {
    std::vector<std::optional<double>> turns(feet.size());
    for (const auto& [first, last] : flat) {
        const double start = directionOf(feet[first]);
        double mean = 0.0;
        for (std::size_t frame = first; frame < last; ++frame) {
            mean += wrapped(directionOf(feet[frame]) - start) / static_cast<double>(last - first);
        }
        for (std::size_t frame = first; frame < last; ++frame) {
            turns[frame] = mean - wrapped(directionOf(feet[frame]) - start);
        }
    }
    return turns;
}

/// How far each end of a foot is above the lower one, measured from how they are when it stands flat, and `EVEN` more.
struct Lift {
    double m_heel = 0.0;
    double m_toe = 0.0;
};

[[nodiscard]] Lift liftOf(const FootTrack& track, std::size_t frame) {
    const double heel = track.m_ankles[frame].y - track.m_ankleHeight;
    const double toe = track.m_toes[frame].y - track.m_toeHeight;
    return {std::max(0.0, heel - toe) + EVEN, std::max(0.0, toe - heel) + EVEN};
}

/// The way from the ankle to the toe in each stretch of `flat`, taken where the foot is flattest, and that of `feet` in
/// every other frame.
[[nodiscard]] std::vector<Vec3d> flattest(
    const std::vector<Vec3d>& feet,
    const FootTrack& track,
    const std::vector<std::pair<std::size_t, std::size_t>>& flat) {
    std::vector<Vec3d> ways = feet;
    for (const auto& [first, last] : flat) {
        Vec3d sum{};
        double weights = 0.0;
        for (std::size_t frame = first; frame < last; ++frame) {
            const Lift lift = liftOf(track, frame);
            const double weight = 1.0 / ((lift.m_heel + lift.m_toe) * (lift.m_heel + lift.m_toe));
            sum = sum + feet[frame] * weight;
            weights += weight;
        }
        std::fill(
            ways.begin() + static_cast<std::ptrdiff_t>(first),
            ways.begin() + static_cast<std::ptrdiff_t>(last),
            sum / weights);
    }
    return ways;
}

/// How much the heel leads the foot of `track`: all where only the heel touches, nothing where only the toe does, and
/// more, the lower it is beside the toe, where both do.
[[nodiscard]] double heelShare(const FootTrack& track, std::size_t frame) {
    if (!track.m_heelTouches[frame] || !track.m_toeTouches[frame]) {
        return track.m_heelTouches[frame] ? 1.0 : 0.0;
    }
    const Lift lift = liftOf(track, frame);
    return lift.m_toe / (lift.m_heel + lift.m_toe);
}

}  // namespace

std::vector<FootPin> pinFoot(const FootTrack& track, std::size_t ramp) {
    const std::size_t frames = track.m_ankles.size();
    std::vector<Vec3d> feet;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        feet.push_back(track.m_toes[frame] - track.m_ankles[frame]);
    }
    const auto flat = flatStretches(track);
    const std::vector<double> turns = faded(steadyingTurns(feet, flat), ramp);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        feet[frame] = turned(feet[frame], turns[frame]);
    }
    const std::vector<Vec3d> flatFeet = flattest(feet, track, flat);

    std::vector<std::optional<Vec3d>> moves(frames);
    Vec3d heel{};
    Vec3d toe{};
    std::size_t start = 0;
    const auto centre = [&](std::size_t end) {
        Vec3d mean{};
        for (std::size_t frame = start; frame < end; ++frame) {
            mean = mean + *moves[frame] / static_cast<double>(end - start);
        }
        for (std::size_t frame = start; frame < end; ++frame) {
            moves[frame] = *moves[frame] - mean;
        }
    };
    const auto touches = [&](const std::vector<bool>& points, std::size_t frame) {
        return frame < frames && points[frame];
    };
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const bool heelStays = track.m_heelTouches[frame] && touches(track.m_heelTouches, frame - 1);
        const bool toeStays = track.m_toeTouches[frame] && touches(track.m_toeTouches, frame - 1);
        if (!heelStays && !toeStays) {
            centre(frame);
            start = frame;
            heel = track.m_ankles[frame];
            toe = heel + flatFeet[frame];
        } else if (!heelStays) {
            heel = toe - flatFeet[frame];
        } else if (!toeStays) {
            toe = heel + flatFeet[frame];
        }
        if (!track.m_heelTouches[frame] && !track.m_toeTouches[frame]) {
            start = frame + 1;
            continue;
        }
        const double share = heelShare(track, frame);
        moves[frame] = heel * share + (toe - feet[frame]) * (1.0 - share) - track.m_ankles[frame];
    }
    centre(frames);
    const std::vector<Vec3d> fadedMoves = faded(moves, ramp);
    std::vector<FootPin> pins;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        pins.push_back({turns[frame], fadedMoves[frame]});
    }
    return pins;
}

}  // namespace MakersDozen::Tools::Motion
