#include "MakersDozen/Tools/MotionModel/Sampling.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <utility>

#include "MakersDozen/Tools/Motion/MotionFeatures.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Values = std::vector<float>;

/// An array and how much of it goes into a sum.
struct Part {
    double m_share = 0.0;
    const Values* m_values = nullptr;
};

[[nodiscard]] Values sumOf(std::span<const Part> parts) {
    Values sum(parts.front().m_values->size());
    for (std::size_t index = 0; index < sum.size(); ++index) {
        double value = 0.0;
        for (const Part& part : parts) {
            value += part.m_share * static_cast<double>((*part.m_values)[index]);
        }
        sum[index] = static_cast<float>(value);
    }
    return sum;
}

/// The times of the steps from noise (0) to the finished clip (1), and how much of both is in the clip at each.
class Schedule final {
public:
    Schedule(std::uint32_t steps, double noiseWidth) : m_steps(steps), m_noiseWidth(noiseWidth) {
    }

    [[nodiscard]] double signal(std::size_t step) const {
        return static_cast<double>(step) / static_cast<double>(m_steps);
    }
    [[nodiscard]] double spread(std::size_t step) const {
        return (1.0 - signal(step)) * m_noiseWidth;
    }
    /// The logarithm of the signal over the spread.
    [[nodiscard]] double ratio(std::size_t step) const {
        return step == 0 ? -std::numeric_limits<double>::infinity() : std::log(signal(step) / spread(step));
    }

private:
    std::uint32_t m_steps;
    double m_noiseWidth;
};

/// The noisy clip at `step + 1`, from the one at `step` and the finished clips seen so far.
[[nodiscard]] Values
predicted(const Schedule& schedule, std::size_t step, const Values& point, const std::vector<Values>& finished) {
    const double gap = schedule.ratio(step + 1) - schedule.ratio(step);
    const double growth = schedule.signal(step + 1) * std::expm1(-gap);
    const double kept = schedule.spread(step + 1) / schedule.spread(step);
    if (step < 2) {
        return sumOf(std::array{Part{kept, &point}, Part{-growth, &finished[step]}});
    }
    const double bend = 0.5 * growth * gap / (schedule.ratio(step - 1) - schedule.ratio(step));
    return sumOf(
        std::array{Part{kept, &point}, Part{bend - growth, &finished[step]}, Part{-bend, &finished[step - 1]}});
}

/// The noisy clip at `step`, from the one at the step before, now that the finished clip at `step` is known too.
[[nodiscard]] Values
corrected(const Schedule& schedule, std::size_t step, const Values& pointBefore, const std::vector<Values>& finished) {
    const std::size_t before = step - 1;
    const double gap = schedule.ratio(step) - schedule.ratio(before);
    const double growth = std::expm1(-gap);
    const double scale = schedule.signal(step) * growth;
    const double kept = schedule.spread(step) / schedule.spread(before);
    if (before < 2) {
        return sumOf(std::array{
            Part{kept, &pointBefore}, Part{-0.5 * scale, &finished[before]}, Part{-0.5 * scale, &finished[step]}});
    }
    const double r = (schedule.ratio(before - 1) - schedule.ratio(before)) / gap;
    const double second = growth / -gap - 1.0;
    const double third = second / -gap - 0.5;
    const double firstMoment = second / growth;
    const double secondMoment = 2.0 * third / growth;
    const double older = (firstMoment - secondMoment) / (1.0 - r);
    const double newer = firstMoment - older;
    return sumOf(std::array{
        Part{kept, &pointBefore},
        Part{-scale * (1.0 - older / r - newer), &finished[before]},
        Part{-scale * older / r, &finished[before - 1]},
        Part{-scale * newer, &finished[step]}});
}

/// The finished clip `network` sees in `noisy`, pushed towards its words and its targets.
[[nodiscard]] ToolResult<Values> guided(
    MotionNetworkInterface& network,
    const Values& noisy,
    double time,
    const SampleCondition& condition,
    const FeatureTargets* targets,
    const SampleSettings& settings) {
    const DenoiserInput nothing{.m_frames = condition.m_frames, .m_noisy = noisy, .m_time = time};
    Values unguided(noisy.size());
    if (const ToolResult<void> run = network.evaluate(nothing, unguided); !run) {
        return ToolResult<Values>::failure(run.error());
    }
    Values finished = unguided;
    Values pushed(noisy.size());
    const auto push = [&](const DenoiserInput& input, double guidance) {
        ToolResult<void> run = network.evaluate(input, pushed);
        for (std::size_t index = 0; run && index < finished.size(); ++index) {
            finished[index] += static_cast<float>(guidance) * (pushed[index] - unguided[index]);
        }
        return run;
    };
    if (condition.m_words != nullptr || condition.m_style) {
        DenoiserInput input = nothing;
        input.m_words = condition.m_words;
        input.m_style = condition.m_style;
        if (const ToolResult<void> run = push(input, settings.m_textGuidance); !run) {
            return ToolResult<Values>::failure(run.error());
        }
    }
    if (targets != nullptr) {
        DenoiserInput input = nothing;
        input.m_targets = targets->m_values;
        input.m_mask = targets->m_mask;
        if (const ToolResult<void> run = push(input, settings.m_targetGuidance); !run) {
            return ToolResult<Values>::failure(run.error());
        }
    }
    return ToolResult<Values>::success(std::move(finished));
}

/// Puts the numbers of `targets` in their places in `clip`.
void writeIn(const FeatureTargets& targets, Values& clip) {
    for (std::size_t index = 0; index < clip.size(); ++index) {
        clip[index] = targets.m_mask[index] != 0.0F ? targets.m_values[index] : clip[index];
    }
}

/// Puts estimates in the place of the targets that the network itself holds: those of the first numbers of a frame,
/// which say where the body is. Beside frames that are free the estimate goes on from what the network made there, so
/// that the clip does not jump where a target is missed.
void releasePath(const FeatureTargets& targets, std::size_t frames, Values& clip) {
    const std::size_t width = clip.size() / frames;
    for (std::size_t feature = 0; feature < Motion::WorldFeatureLayout::POSITIONS; ++feature) {
        const auto isFree = [&](std::size_t frame) {
            return frame < frames && targets.m_mask[frame * width + feature] == 0.0F;
        };
        const auto goOn = [&](std::size_t near, std::size_t next) {
            const float value = clip[near * width + feature];
            return isFree(next) ? 2.0F * value - clip[next * width + feature] : value;
        };
        std::vector<std::pair<std::size_t, float>> estimates;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const bool isAfterFree = frame > 0 && isFree(frame - 1);
            const bool isBeforeFree = isFree(frame + 1);
            if (isFree(frame) || (!isAfterFree && !isBeforeFree)) {
                continue;
            }
            const float before = isAfterFree ? goOn(frame - 1, frame > 1 ? frame - 2 : frames) : 0.0F;
            const float after = isBeforeFree ? goOn(frame + 1, frame + 2) : 0.0F;
            estimates.emplace_back(frame, isAfterFree && isBeforeFree ? 0.5F * (before + after) : before + after);
        }
        for (const auto& [frame, estimate] : estimates) {
            clip[frame * width + feature] = estimate;
        }
    }
}

}  // namespace

std::vector<float> normalNoise(std::uint64_t seed, std::size_t count) {
    std::mt19937_64 numbers(seed);
    const auto between0And1 = [&] { return (static_cast<double>(numbers() >> 11U) + 0.5) * 0x1.0p-53; };
    std::vector<float> noise;
    noise.reserve(count + 1);
    while (noise.size() < count) {
        const double radius = std::sqrt(-2.0 * std::log(between0And1()));
        const double angle = 2.0 * std::numbers::pi * between0And1();
        noise.push_back(static_cast<float>(radius * std::cos(angle)));
        noise.push_back(static_cast<float>(radius * std::sin(angle)));
    }
    noise.resize(count);
    return noise;
}

ToolResult<std::vector<float>> sampleClip(
    MotionNetworkInterface& network,
    std::span<const float> noise,
    const SampleCondition& condition,
    const SampleSettings& settings) {
    const Schedule schedule(settings.m_steps, settings.m_noiseWidth);
    Values point(noise.size());
    std::ranges::transform(noise, point.begin(), [&](float value) {
        return static_cast<float>(settings.m_noiseWidth * static_cast<double>(value));
    });
    Values pointBefore;
    std::vector<Values> finished;
    for (std::size_t step = 0;; ++step) {
        const std::span<const float> last = finished.empty() ? std::span<const float>() : finished.back();
        const FeatureTargets* targets = condition.m_targets ? &condition.m_targets(last) : nullptr;
        ToolResult<Values> seen = guided(network, point, schedule.signal(step), condition, targets, settings);
        if (!seen) {
            return seen;
        }
        if (!std::ranges::all_of(seen.value(), [](float value) { return std::isfinite(value); })) {
            return Common::toolFailure<Values>(
                ToolErrorCode::INVALID_DATA,
                "the network gave a number that is not finite at step " + std::to_string(step + 1) + " of " +
                    std::to_string(settings.m_steps));
        }
        if (step + 1 >= settings.m_steps) {
            if (targets != nullptr) {
                releasePath(*targets, condition.m_frames, seen.value());
            }
            return seen;
        }
        finished.push_back(std::move(seen).value());
        if (targets != nullptr) {
            writeIn(*targets, finished.back());
        }
        if (step >= 1) {
            point = corrected(schedule, step, pointBefore, finished);
        }
        pointBefore = std::move(point);
        point = predicted(schedule, step, pointBefore, finished);
    }
}

}  // namespace MakersDozen::Tools::MotionModel
