#include "MakersDozen/Tools/MotionModel/MotionGenerator.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <numbers>
#include <numeric>
#include <tuple>
#include <utility>

#include "Machine.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/MotionDigest.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "TakeMaker.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Motion::MotionClip;
using Motion::MotionRequest;

constexpr double RADIANS = std::numbers::pi / 180.0;
/// How far a bone of two equal skeletons may be from its place in the other, in metres or as a part of a turn.
constexpr double SAME_REST = 1e-3;
constexpr std::size_t NEAREST_CAPTIONS = 3;
/// Two takes whose feet slide this nearly as fast count as the same, in metres per second.
constexpr double SAME_SKATE = 0.005;

template <typename T>
[[nodiscard]] ToolResult<T> refused(const std::string& field, const std::string& reason) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, field + ": " + reason);
}

/// The first bone in which two skeletons differ; empty when there is none.
[[nodiscard]] std::string differingBone(const Motion::ClipSkeleton& a, const Motion::ClipSkeleton& b) {
    if (a.m_names.size() != b.m_names.size()) {
        return std::to_string(a.m_names.size()) + " bones instead of " + std::to_string(b.m_names.size());
    }
    for (std::size_t bone = 0; bone < a.m_names.size(); ++bone) {
        const Common::RigidTransform between = Common::compose(Common::inverse(a.m_rest[bone]), b.m_rest[bone]);
        if (a.m_names[bone] != b.m_names[bone] || a.m_parents[bone] != b.m_parents[bone] ||
            Common::length(between.translation) > SAME_REST || Motion::rotationAngle(between.rotation) > SAME_REST) {
            return "'" + a.m_names[bone] + "' differs";
        }
    }
    return {};
}

/// The clip at `path`, which the field `field` of a request names, with contacts.
[[nodiscard]] ToolResult<MotionClip>
loadSource(const std::filesystem::path& path, const std::string& field, const Motion::ClipSkeleton& skeleton) {
    const ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return refused<MotionClip>(field, text.error().m_message);
    }
    ToolResult<MotionClip> clip = Motion::parseClipJson(text.value());
    if (!clip) {
        return refused<MotionClip>(field, clip.error().m_message);
    }
    if (const std::string bone = differingBone(clip.value().m_skeleton, skeleton); !bone.empty()) {
        return refused<MotionClip>(field, "the clip is on another skeleton than the model: " + bone);
    }
    if (clip.value().m_contacts.empty()) {
        if (const ToolResult<void> found = Motion::findFootContacts(clip.value()); !found) {
            return refused<MotionClip>(field, found.error().m_message);
        }
    }
    return clip;
}

[[nodiscard]] bool isAtDatasetRate(const MotionClip& clip) {
    return std::abs(clip.m_frameSeconds - Motion::DATASET_FRAME_SECONDS) < 1e-6;
}

/// A clip to make with frames of other clips before its start and after its end.
struct Plan {
    Scene m_scene;
    /// The first frame of the scene that belongs to the clip, and how many do.
    std::size_t m_first = 0;
    std::size_t m_frames = 0;
};

/// The plan for a clip of `frames` frames that has the targets of `request`; `sources` are the clips of its poses.
[[nodiscard]] ToolResult<Plan>
planTargets(const MotionRequest& request, const std::vector<MotionClip>& sources, std::size_t frames) {
    struct Held {
        MotionClip m_clip;
        std::size_t m_frame = 0;
        std::size_t m_at = 0;
        bool m_isPlaced = false;
        std::size_t m_before = 0;
        std::size_t m_after = 0;
    };
    std::vector<Held> poses;
    Plan plan{.m_scene = {}, .m_first = 0, .m_frames = frames};
    std::size_t after = 0;
    for (std::size_t index = 0; index < request.m_poses.size(); ++index) {
        const Motion::RequestedPose& pose = request.m_poses[index];
        const std::size_t last = Motion::frameCount(sources[index]) - 1;
        Held held;
        held.m_frame = pose.m_frame.value_or(last);
        if (held.m_frame > last) {
            return refused<Plan>(
                "poses[" + std::to_string(index) + "].frame",
                "the last frame of '" + pose.m_clip + "' is " + std::to_string(last));
        }
        held.m_at = pose.m_at ? frameAt(*pose.m_at) : frames - 1;
        held.m_isPlaced = pose.m_place.has_value() || held.m_at == 0;
        const auto [x, z] = pose.m_place.value_or(std::pair{0.0, 0.0});
        held.m_clip = placedClip(sources[index], held.m_frame, x, z, pose.m_heading * RADIANS);
        held.m_before = held.m_at == 0 ? std::min(SECOND, held.m_frame) : 0;
        held.m_after = held.m_at + 1 == frames ? std::min(SECOND, last - held.m_frame) : 0;
        plan.m_first = std::max(plan.m_first, held.m_before);
        after = std::max(after, held.m_after);
        poses.push_back(std::move(held));
    }
    plan.m_scene.m_frames = plan.m_first + frames + after;
    Motion::ClipTargets& targets = plan.m_scene.m_targets;
    for (const Held& held : poses) {
        for (std::size_t frame = held.m_frame - held.m_before; frame <= held.m_frame + held.m_after; ++frame) {
            targets.m_poses.push_back(poseOf(held.m_clip, frame, plan.m_first + held.m_at + frame - held.m_frame));
            targets.m_poses.back().m_isPlaced = held.m_isPlaced;
        }
    }
    for (const Motion::RequestedPoint& point : request.m_path) {
        targets.m_path.push_back(
            {.m_frame = plan.m_first + frameAt(point.m_at),
             .m_x = point.m_x,
             .m_z = point.m_z,
             .m_heading = point.m_heading ? std::optional(*point.m_heading * RADIANS) : std::nullopt});
    }
    for (const Motion::RequestedReach& reach : request.m_reaches) {
        targets.m_limbs.push_back(
            {.m_frame = plan.m_first + frameAt(reach.m_at), .m_limb = reach.m_limb, .m_place = reach.m_place});
    }
    const bool hasStart =
        std::ranges::any_of(poses, [](const Held& held) { return held.m_at == 0; }) ||
        std::ranges::any_of(request.m_path, [](const auto& point) { return frameAt(point.m_at) == 0; });
    if (!hasStart) {
        targets.m_path.push_back(
            {.m_frame = 0,
             .m_x = 0.0,
             .m_z = 0.0,
             .m_heading = request.m_path.empty() ? std::optional(0.0) : std::nullopt});
    }
    return ToolResult<Plan>::success(std::move(plan));
}

/// The plan for making the frames of `source` anew that lie in the stretch `edit` names.
[[nodiscard]] ToolResult<Plan> planEdit(const Motion::RequestedEdit& edit, const MotionClip& source) {
    if (!isAtDatasetRate(source)) {
        return refused<Plan>("edit.clip", "only a clip of 30 frames a second can be edited");
    }
    const std::size_t last = Motion::frameCount(source) - 1;
    const std::size_t from = frameAt(edit.m_from);
    const std::size_t to = frameAt(edit.m_to);
    if (to > last) {
        return refused<Plan>("edit.to", "is after the end of '" + edit.m_clip + "'");
    }
    const std::size_t first = from - std::min(SECOND, from);
    Plan plan{.m_scene = {}, .m_first = from - first, .m_frames = to - from + 1};
    plan.m_scene.m_frames = std::min(to + SECOND, last) - first + 1;
    Motion::ClipTargets& targets = plan.m_scene.m_targets;
    for (std::size_t frame = first; frame < first + plan.m_scene.m_frames; ++frame) {
        if (frame < from || frame > to) {
            targets.m_poses.push_back(poseOf(source, frame, frame - first));
        }
    }
    if (from == 0) {
        const Common::Vec3d start = Motion::smoothRootPath(source.m_rootPositions, source.m_frameSeconds).front();
        targets.m_path.push_back({.m_frame = 0, .m_x = start.x, .m_z = start.z});
    }
    return ToolResult<Plan>::success(std::move(plan));
}

[[nodiscard]] std::vector<NearCaption> nearestCaptions(const ModelInfo& info, const std::vector<float>& words) {
    std::vector<double> likeness;
    for (std::size_t caption = 0; !words.empty() && caption < info.m_captions.size(); ++caption) {
        likeness.push_back(std::inner_product(
            words.begin(),
            words.end(),
            info.m_captionVectors.begin() + static_cast<std::ptrdiff_t>(caption * words.size()),
            0.0));
    }
    std::vector<std::size_t> order(likeness.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, std::ranges::greater{}, [&](std::size_t caption) { return likeness[caption]; });
    std::vector<NearCaption> nearest;
    for (const std::size_t caption : order) {
        const auto isListed = [&](const NearCaption& near) {
            return near.m_caption.m_text == info.m_captions[caption].m_text;
        };
        if (nearest.size() < NEAREST_CAPTIONS && std::ranges::none_of(nearest, isListed)) {
            nearest.push_back({info.m_captions[caption], likeness[caption]});
        }
    }
    return nearest;
}

/// The texts of `all` that are not empty, each once, joined by `between`.
[[nodiscard]] std::string joined(const std::vector<std::string>& all, std::string_view between) {
    std::vector<std::string> once;
    for (const std::string& text : all) {
        if (!text.empty() && std::ranges::find(once, text) == once.end()) {
            once.push_back(text);
        }
    }
    std::string list;
    for (const std::string& text : once) {
        list += (list.empty() ? "" : std::string(between)) + text;
    }
    return list;
}

/// Where a clip comes from that the model behind `info` made with frames of `sources`: its terms are the strictest of
/// them all.
[[nodiscard]] Motion::ClipProvenance provenanceOf(const ModelInfo& info, const std::vector<MotionClip>& sources) {
    std::vector<std::string> licences{info.m_licence};
    std::vector<std::string> credits = info.m_credits;
    std::vector<std::string> terms = info.m_terms;
    for (const MotionClip& source : sources) {
        licences.push_back(source.m_provenance.m_licence);
        credits.push_back(source.m_provenance.m_attribution);
        terms.push_back(source.m_provenance.m_terms);
    }
    std::string strictest(Motion::RELEASE_TERMS);
    for (const std::string_view stricter : {Motion::PENDING_TERMS, Motion::DEMO_TERMS}) {
        if (std::ranges::find(terms, stricter) != terms.end()) {
            strictest = stricter;
        }
    }
    return {
        .m_source = "md-motion/" + info.m_version,
        .m_take = {},
        .m_licence = joined(licences, " AND "),
        .m_attribution = joined(credits, "; "),
        .m_terms = strictest};
}

/// A request with everything it names.
struct Order {
    const MotionRequest& m_request;
    /// What tells the request from others (`Motion::hashMotionRequest`).
    std::string m_hash;
    std::optional<std::size_t> m_style;
    /// The clips of its poses, or the one to edit.
    std::vector<MotionClip> m_sources;

    [[nodiscard]] bool hasTargets() const noexcept {
        return !m_request.m_poses.empty() || !m_request.m_path.empty() || !m_request.m_reaches.empty();
    }
};

[[nodiscard]] ToolResult<Order>
readOrder(const MotionRequest& request, const std::filesystem::path& directory, const ModelInfo& info) {
    if (const ToolResult<void> checked = Motion::checkMotionRequest(request); !checked) {
        return ToolResult<Order>::failure(checked.error());
    }
    Order order{.m_request = request, .m_hash = {}, .m_style = {}, .m_sources = {}};
    if (request.m_style) {
        const auto style = std::ranges::find(info.m_styles, *request.m_style);
        if (style == info.m_styles.end()) {
            return refused<Order>("style", "the model knows no style '" + *request.m_style + "'");
        }
        order.m_style = static_cast<std::size_t>(style - info.m_styles.begin());
    }
    std::vector<std::pair<std::string, std::string>> named;
    for (std::size_t index = 0; index < request.m_poses.size(); ++index) {
        named.emplace_back("poses[" + std::to_string(index) + "].clip", request.m_poses[index].m_clip);
    }
    if (request.m_edit) {
        named.emplace_back("edit.clip", request.m_edit->m_clip);
    }
    for (const auto& [field, clip] : named) {
        ToolResult<MotionClip> source = loadSource(directory / clip, field, info.m_skeleton);
        if (!source) {
            return ToolResult<Order>::failure(source.error());
        }
        order.m_sources.push_back(
            request.m_edit || isAtDatasetRate(source.value())
                ? std::move(source).value()
                : Motion::resampleClip(source.value(), Motion::DATASET_FRAME_SECONDS));
    }
    ToolResult<std::string> hash = Motion::hashMotionRequest(request, directory);
    if (!hash) {
        return ToolResult<Order>::failure(hash.error());
    }
    order.m_hash = std::move(hash).value();
    return ToolResult<Order>::success(std::move(order));
}

/// The time of the last target of `request`, in seconds.
[[nodiscard]] double latestTarget(const MotionRequest& request) {
    double latest = 0.0;
    for (const Motion::RequestedPose& pose : request.m_poses) {
        latest = std::max(latest, pose.m_at.value_or(0.0));
    }
    for (const Motion::RequestedPoint& point : request.m_path) {
        latest = std::max(latest, point.m_at);
    }
    for (const Motion::RequestedReach& reach : request.m_reaches) {
        latest = std::max(latest, reach.m_at);
    }
    return latest;
}

[[nodiscard]] ToolResult<double>
secondsOf(const Order& order, MotionNetworkInterface& network, const EncodedText& words) {
    if (order.m_request.m_edit) {
        const MotionClip& source = order.m_sources.front();
        return ToolResult<double>::success(source.m_frameSeconds * static_cast<double>(Motion::frameCount(source) - 1));
    }
    if (order.m_request.m_seconds) {
        return ToolResult<double>::success(*order.m_request.m_seconds);
    }
    const ToolResult<double> likely = network.likelySeconds(words);
    return likely ? ToolResult<double>::success(std::max(likely.value(), latestTarget(order.m_request))) : likely;
}

[[nodiscard]] ToolResult<Plan> planOf(const Order& order, double seconds) {
    if (order.m_request.m_edit) {
        return planEdit(*order.m_request.m_edit, order.m_sources.front());
    }
    const std::size_t frames = frameAt(seconds) + 1;
    if (order.hasTargets()) {
        return planTargets(order.m_request, order.m_sources, frames);
    }
    return ToolResult<Plan>::success({.m_scene = {}, .m_first = 0, .m_frames = frames});
}

/// The clip that comes of `made`, what was made for `plan`.
[[nodiscard]] MotionClip clipFor(const Order& order, const Plan& plan, MotionClip made) {
    if (!order.m_request.m_edit) {
        return order.hasTargets() ? Motion::sliceClip(made, plan.m_first, plan.m_first + plan.m_frames)
                                  : std::move(made);
    }
    MotionClip edited = order.m_sources.front();
    const std::size_t from = frameAt(order.m_request.m_edit->m_from);
    for (std::size_t frame = 0; frame < plan.m_frames; ++frame) {
        copyFrame(made, plan.m_first + frame, edited, from + frame);
    }
    edited.m_loops = edited.m_loops && from > 0 && from + plan.m_frames < Motion::frameCount(edited);
    return edited;
}

/// Works out how good `take` is; `words` is the vector of the prompt.
[[nodiscard]] ToolResult<void> rateTake(
    GeneratedTake& take,
    const std::string& prompt,
    MotionNetworkInterface& network,
    const std::vector<float>& words) {
    const ToolResult<Motion::MotionDigest> digest = Motion::clipDigest(take.m_clip);
    if (!digest) {
        return ToolResult<void>::failure(digest.error());
    }
    take.m_disagreements = Motion::captionDisagreements(prompt, digest.value());
    take.m_footSkate = Motion::footSkate(take.m_clip);
    const ToolResult<std::vector<float>> look =
        network.clipVector(Motion::worldFeatures(take.m_clip).m_values, Motion::frameCount(take.m_clip));
    if (!look) {
        return ToolResult<void>::failure(look.error());
    }
    if (!look.value().empty() && !words.empty()) {
        take.m_match = std::inner_product(look.value().begin(), look.value().end(), words.begin(), 0.0);
    }
    if (take.m_clip.m_loops) {
        const ToolResult<double> jolt = Motion::seamJolt(take.m_clip);
        if (!jolt) {
            return ToolResult<void>::failure(jolt.error());
        }
        take.m_seamJolt = jolt.value();
    }
    return ToolResult<void>::success();
}

/// Smaller for a better take.
[[nodiscard]] std::tuple<bool, double, double> rankOf(const GeneratedTake& take) {
    return {!take.m_disagreements.empty(), std::floor(take.m_footSkate / SAME_SKATE), -take.m_match.value_or(0.0)};
}

[[nodiscard]] double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace

ToolResult<MotionGenerator> MotionGenerator::create(
    TextEncoderInterface& encoder,
    MotionNetworkInterface& network,
    ModelInfo info,
    const Motion::ClipSkeleton& skeleton,
    Motion::ClipLimits limits) {
    if (const std::string bone = differingBone(info.m_skeleton, skeleton); !bone.empty()) {
        return Common::toolFailure<MotionGenerator>(
            ToolErrorCode::UNSUPPORTED,
            "the motion model " + info.m_version + " was made for another skeleton than this build's: " + bone);
    }
    return ToolResult<MotionGenerator>::success(MotionGenerator(encoder, network, std::move(info), std::move(limits)));
}

MotionGenerator::MotionGenerator(
    TextEncoderInterface& encoder,
    MotionNetworkInterface& network,
    ModelInfo info,
    Motion::ClipLimits limits) :
        m_encoder(&encoder), m_network(&network), m_info(std::move(info)), m_limits(std::move(limits)) {
}

ToolResult<GeneratedClips> MotionGenerator::generate(
    const MotionRequest& request,
    const std::filesystem::path& directory) {
    using Result = ToolResult<GeneratedClips>;
    const ToolResult<Order> order = readOrder(request, directory, m_info);
    if (!order) {
        return Result::failure(order.error());
    }
    GeneratedClips result;
    const auto start = std::chrono::steady_clock::now();
    const ToolResult<EncodedText> words = m_encoder->encode(request.m_prompt);
    if (!words) {
        return Result::failure(words.error());
    }
    result.m_textSeconds = secondsSince(start);
    result.m_unread = words.value().m_left;
    const ToolResult<std::vector<float>> meaning = m_network->wordsVector(words.value());
    if (!meaning) {
        return Result::failure(meaning.error());
    }
    result.m_nearest = nearestCaptions(m_info, meaning.value());
    result.m_isFarFromLearned = !result.m_nearest.empty() && result.m_nearest.front().m_likeness < FAR_FROM_LEARNED;
    const ToolResult<double> seconds = secondsOf(order.value(), *m_network, words.value());
    if (!seconds) {
        return Result::failure(seconds.error());
    }
    result.m_seconds = seconds.value();
    const ToolResult<Plan> plan = planOf(order.value(), seconds.value());
    if (!plan) {
        return Result::failure(plan.error());
    }

    const SampleSettings settings{
        .m_steps = m_info.m_steps,
        .m_noiseWidth = m_info.m_noiseWidth,
        .m_textGuidance = request.m_textGuidance.value_or(m_info.m_textGuidance),
        .m_targetGuidance = request.m_targetGuidance.value_or(m_info.m_targetGuidance)};
    const auto makeTake = [&](std::uint64_t seed) -> ToolResult<GeneratedTake> {
        TakeMaker maker(
            *m_network,
            m_info,
            m_limits,
            {.m_words = &words.value(), .m_style = order.value().m_style},
            settings,
            seed);
        const bool isFree = !order.value().hasTargets() && !request.m_edit;
        ToolResult<MadeClip> made = request.m_loops ? maker.makeLoop(seconds.value())
                                    : isFree        ? maker.makeFree(plan.value().m_frames)
                                                    : maker.make(plan.value().m_scene);
        result.m_networkSeconds += maker.networkSeconds();
        result.m_repairSeconds += maker.repairSeconds();
        if (!made) {
            return ToolResult<GeneratedTake>::failure(made.error());
        }
        GeneratedTake take;
        take.m_clip = clipFor(order.value(), plan.value(), std::move(made.value().m_clip));
        take.m_clip.m_name = request.m_name;
        take.m_clip.m_hands = request.m_hands.value_or(take.m_clip.m_hands);
        take.m_clip.m_provenance = provenanceOf(m_info, order.value().m_sources);
        take.m_clip.m_provenance.m_take = order.value().m_hash + ":" + std::to_string(seed);
        take.m_seed = seed;
        take.m_repair = std::move(made.value().m_repair);
        const ToolResult<void> rated = rateTake(take, request.m_prompt, *m_network, meaning.value());
        return rated ? ToolResult<GeneratedTake>::success(std::move(take))
                     : ToolResult<GeneratedTake>::failure(rated.error());
    };
    for (std::uint32_t index = 0; index < request.m_takes; ++index) {
        ToolResult<GeneratedTake> take = makeTake(request.m_seed + index);
        if (take) {
            result.m_takes.push_back(std::move(take).value());
        } else {
            result.m_dropped.push_back({request.m_seed + index, take.error().m_message});
        }
    }
    if (result.m_takes.empty()) {
        return Common::toolFailure<GeneratedClips>(
            ToolErrorCode::UNSUPPORTED, "no take could be made: " + result.m_dropped.front().m_reason);
    }
    std::ranges::stable_sort(result.m_takes, {}, rankOf);
    result.m_peakMemory = peakMemory();
    return Result::success(std::move(result));
}

}  // namespace MakersDozen::Tools::MotionModel
