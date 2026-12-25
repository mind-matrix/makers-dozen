#include "GenerateCommands.h"

#include <cmath>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Common/Sha256.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/MotionRequest.h"
#include "MakersDozen/Tools/MotionModel/GgmlNetworks.h"
#include "MakersDozen/Tools/MotionModel/ModelStore.h"
#include "MakersDozen/Tools/MotionModel/MotionGenerator.h"

namespace MakersDozen::Tools::Cli {
namespace {

using Common::ToolResult;
using Json = nlohmann::json;

constexpr double DEGREES = 180.0 / std::numbers::pi;
/// How far a clip may stay from its targets without a word, in metres and in radians.
constexpr double MET_PLACE = 0.001;
constexpr double MET_ANGLE = 0.1 / DEGREES;

[[nodiscard]] std::string describe(const std::filesystem::path& path, const Common::ToolError& error) {
    return path.string() + ": " + std::string(Common::toolErrorCodeName(error.m_code)) + ": " + error.m_message;
}

/// A model that is ready to make clips.
struct Model {
    std::unique_ptr<MotionModel::GgmlTextEncoder> m_encoder;
    std::unique_ptr<MotionModel::GgmlMotionNetwork> m_network;
    std::optional<MotionModel::MotionGenerator> m_generator;
};

/// Opens the models of a command and keeps the last one for the next request.
class ModelShelf final {
public:
    [[nodiscard]] static ToolResult<ModelShelf> create(const Command& command) {
        const ToolResult<std::unique_ptr<Character::AnnyModel>> anny = Character::AnnyModel::create(*command.m_anny);
        if (!anny) {
            return ToolResult<ModelShelf>::failure(anny.error());
        }
        ToolResult<Motion::ClipSkeleton> skeleton = Motion::canonicalSkeleton(*anny.value());
        if (!skeleton) {
            return ToolResult<ModelShelf>::failure(skeleton.error());
        }
        ToolResult<Motion::ClipLimits> limits = Motion::canonicalLimits(*anny.value());
        if (!limits) {
            return ToolResult<ModelShelf>::failure(limits.error());
        }
        return ToolResult<ModelShelf>::success(
            ModelShelf(command, std::move(skeleton).value(), std::move(limits).value()));
    }

    /// The model called `name`, the newest one without a name, or the one of the command line in place of both.
    [[nodiscard]] ToolResult<Model*> open(const std::optional<std::string>& name) {
        if (m_model && (m_command.m_model || name == m_name)) {
            return ToolResult<Model*>::success(m_model.get());
        }
        ToolResult<std::unique_ptr<Model>> loaded = load(name);
        if (!loaded) {
            return ToolResult<Model*>::failure(loaded.error());
        }
        m_model = std::move(loaded).value();
        m_name = name;
        return ToolResult<Model*>::success(m_model.get());
    }

private:
    ModelShelf(Command command, Motion::ClipSkeleton skeleton, Motion::ClipLimits limits) :
            m_command(std::move(command)), m_skeleton(std::move(skeleton)), m_limits(std::move(limits)) {
    }

    [[nodiscard]] ToolResult<std::unique_ptr<Model>> load(const std::optional<std::string>& name) const {
        using Result = ToolResult<std::unique_ptr<Model>>;
        MotionModel::ModelFiles files;
        std::optional<std::string> hash;
        std::string repair;
        if (m_command.m_model) {
            files = {.m_motion = *m_command.m_model, .m_text = *m_command.m_textModel};
        } else {
            const auto models = MotionModel::publishedModels();
            const auto published = models ? MotionModel::findPublished(models.value(), name)
                                          : ToolResult<MotionModel::PublishedModel>::failure(models.error());
            if (!published) {
                return Result::failure(published.error());
            }
            const ToolResult<std::filesystem::path> cache = MotionModel::modelCache();
            if (!cache) {
                return Result::failure(cache.error());
            }
            ToolResult<MotionModel::ModelFiles> cached = MotionModel::cachedModel(published.value(), cache.value());
            if (!cached) {
                return Result::failure(cached.error());
            }
            files = std::move(cached).value();
            hash = published.value().m_motion.m_hash;
            repair = "; fetch it again with md motion fetch-model " + published.value().m_name;
        }
        const auto failure = [&](Common::ToolError error) {
            error.m_message += repair;
            return Result::failure(std::move(error));
        };
        const MotionModel::NetworkSettings settings{
            .m_threads =
                static_cast<std::uint32_t>(std::min<std::uint64_t>(m_command.m_threads.value_or(0), UINT32_MAX))};
        auto model = std::make_unique<Model>();
        auto network = MotionModel::GgmlMotionNetwork::create(files.m_motion, hash, settings);
        if (!network) {
            return failure(network.error());
        }
        model->m_network = std::move(network).value();
        ToolResult<std::string> textHash = ToolResult<std::string>::success(model->m_network->info().m_textModelHash);
        if (textHash.value().empty()) {
            textHash = Common::sha256OfFile(files.m_text);
        }
        if (!textHash) {
            return failure(textHash.error());
        }
        auto encoder = MotionModel::GgmlTextEncoder::create(files.m_text, textHash.value(), settings);
        if (!encoder) {
            return failure(encoder.error());
        }
        model->m_encoder = std::move(encoder).value();
        auto generator = MotionModel::MotionGenerator::create(
            *model->m_encoder, *model->m_network, model->m_network->info(), m_skeleton, m_limits);
        if (!generator) {
            return failure(generator.error());
        }
        model->m_generator.emplace(std::move(generator).value());
        return Result::success(std::move(model));
    }

    Command m_command;
    Motion::ClipSkeleton m_skeleton;
    Motion::ClipLimits m_limits;
    std::unique_ptr<Model> m_model;
    std::optional<std::string> m_name;
};

[[nodiscard]] Json toJson(const Motion::TargetErrors& errors) {
    return {{"metres", errors.m_place}, {"degrees", errors.m_angle * DEGREES}, {"handsAndFeetMetres", errors.m_limb}};
}

[[nodiscard]] Json toJson(const MotionModel::GeneratedTake& take, const std::filesystem::path& file) {
    const Motion::GroundMove pass = Motion::passOf(take.m_clip);
    const double seconds = take.m_clip.m_frameSeconds * static_cast<double>(Motion::frameCount(take.m_clip) - 1);
    Json json{
        {"clip", file.filename().string()},
        {"seed", take.m_seed},
        {"seconds", seconds},
        {"speed", std::hypot(pass.m_x, pass.m_z) / seconds},
        {"footSkate", take.m_footSkate},
        {"disagreements", take.m_disagreements},
        {"targetErrorBefore", toJson(take.m_repair.m_before)},
        {"targetErrorAfter", toJson(take.m_repair.m_after)},
        {"limitedJoints", Json::array()}};
    if (take.m_match) {
        json["match"] = *take.m_match;
    }
    if (take.m_seamJolt) {
        json["loopSeam"] = *take.m_seamJolt;
    }
    for (const Motion::JointCorrection& joint : take.m_repair.m_joints) {
        json["limitedJoints"].push_back(
            {{"bone", joint.m_bone},
             {"degrees", joint.m_angle * DEGREES},
             {"frames", joint.m_frames},
             {"framesLeftAsPosed", joint.m_kept}});
    }
    return json;
}

[[nodiscard]] Json reportOf(
    const Motion::MotionRequest& request,
    const MotionModel::GeneratedClips& clips,
    const MotionModel::GgmlMotionNetwork& network) {
    const MotionModel::ModelInfo& info = network.info();
    Json report{
        {"formatVersion", 1},
        {"name", request.m_name},
        {"model",
         {{"version", info.m_version},
          {"sha256", network.hash()},
          {"manifest", info.m_manifestHash},
          {"code", info.m_codeCommit},
          {"isPilot", info.m_isPilot}}},
        {"seconds", clips.m_seconds},
        {"unreadPrompt", clips.m_unread},
        {"nearestCaptions", Json::array()},
        {"isFarFromLearned", clips.m_isFarFromLearned},
        {"secondsText", clips.m_textSeconds},
        {"secondsNetwork", clips.m_networkSeconds},
        {"secondsCleanup", clips.m_repairSeconds},
        {"takes", Json::array()},
        {"droppedTakes", Json::array()}};
    if (clips.m_peakMemory) {
        report["peakMemory"] = *clips.m_peakMemory;
    }
    for (const MotionModel::NearCaption& near : clips.m_nearest) {
        report["nearestCaptions"].push_back(
            {{"caption", near.m_caption.m_text}, {"segment", near.m_caption.m_segment}, {"likeness", near.m_likeness}});
    }
    for (const MotionModel::DroppedTake& dropped : clips.m_dropped) {
        report["droppedTakes"].push_back({{"seed", dropped.m_seed}, {"reason", dropped.m_reason}});
    }
    return report;
}

/// What an author should know about `clips` beside that they were made.
[[nodiscard]] std::vector<std::string> warningsOf(const MotionModel::GeneratedClips& clips) {
    std::vector<std::string> warnings;
    if (!clips.m_unread.empty()) {
        warnings.push_back("the prompt is too long; its end was not read: '" + clips.m_unread + "'");
    }
    if (clips.m_isFarFromLearned) {
        std::string nearest;
        for (const MotionModel::NearCaption& near : clips.m_nearest) {
            nearest += (nearest.empty() ? "'" : ", '") + near.m_caption.m_text + "'";
        }
        warnings.push_back("the model has not learned anything like the prompt; nearest are " + nearest);
    }
    for (const MotionModel::DroppedTake& dropped : clips.m_dropped) {
        warnings.push_back("dropped the take of seed " + std::to_string(dropped.m_seed) + ": " + dropped.m_reason);
    }
    return warnings;
}

[[nodiscard]] std::vector<std::string> warningsOf(const MotionModel::GeneratedTake& take) {
    std::vector<std::string> warnings;
    for (const std::string& disagreement : take.m_disagreements) {
        warnings.push_back("does not do what the prompt says: " + disagreement);
    }
    const Motion::TargetErrors& left = take.m_repair.m_after;
    if (left.m_place > MET_PLACE || left.m_angle > MET_ANGLE || left.m_limb > MET_PLACE) {
        warnings.push_back(
            "stays " + std::to_string(std::lround(std::max(left.m_place, left.m_limb) * 1000.0)) + " mm and " +
            std::to_string(std::lround(left.m_angle * DEGREES)) + " degrees from its targets");
    }
    for (const Motion::JointCorrection& joint : take.m_repair.m_joints) {
        if (joint.m_kept > 0) {
            warnings.push_back("a pose bends '" + joint.m_bone + "' further than a joint goes; it was left as it is");
        }
    }
    return warnings;
}

/// The path of a request or clip without its extension.
[[nodiscard]] std::string stemOf(const std::filesystem::path& path) {
    std::string text = path.string();
    for (const std::string_view extension : {Motion::MOTION_REQUEST_EXTENSION, Motion::CLIP_EXTENSION}) {
        if (text.ends_with(extension)) {
            text.resize(text.size() - extension.size());
        }
    }
    return text;
}

/// A request and where the files that come of it go.
struct Job {
    Motion::MotionRequest m_request;
    std::string m_stem;
};

[[nodiscard]] ToolResult<Job> readJob(const std::filesystem::path& path) {
    const ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return ToolResult<Job>::failure(text.error());
    }
    ToolResult<Motion::MotionRequest> request = Motion::parseMotionRequest(text.value());
    return request ? ToolResult<Job>::success({std::move(request).value(), stemOf(path)})
                   : ToolResult<Job>::failure(request.error());
}

[[nodiscard]] Job jobOf(const Command& command) {
    const std::string stem = stemOf(*command.m_output);
    Motion::MotionRequest request{
        .m_name = std::filesystem::path(stem).filename().string(), .m_prompt = *command.m_prompt};
    request.m_seconds = command.m_seconds;
    request.m_seed = command.m_seed.value_or(0);
    request.m_takes = static_cast<std::uint32_t>(std::min<std::uint64_t>(command.m_takes.value_or(1), UINT32_MAX));
    request.m_loops = command.m_loop;
    return {std::move(request), stem};
}

/// Makes the clips of `job` and writes them and their report. Returns lines about them.
[[nodiscard]] ToolResult<CommandOutcome> runJob(const Job& job, ModelShelf& shelf) {
    using Result = ToolResult<CommandOutcome>;
    const ToolResult<Model*> model = shelf.open(job.m_request.m_model);
    if (!model) {
        return Result::failure(model.error());
    }
    const ToolResult<MotionModel::GeneratedClips> clips =
        model.value()->m_generator->generate(job.m_request, std::filesystem::path(job.m_stem).parent_path());
    if (!clips) {
        return Result::failure(clips.error());
    }
    CommandOutcome outcome;
    for (const std::string& warning : warningsOf(clips.value())) {
        outcome.m_errors.push_back(job.m_stem + ": warning: " + warning);
    }
    Json report = reportOf(job.m_request, clips.value(), *model.value()->m_network);
    for (std::size_t index = 0; index < clips.value().m_takes.size(); ++index) {
        const MotionModel::GeneratedTake& take = clips.value().m_takes[index];
        const std::filesystem::path file =
            job.m_stem + (index == 0 ? "" : "." + std::to_string(index + 1)) + std::string(Motion::CLIP_EXTENSION);
        if (const ToolResult<void> written = Common::writeFileText(file, Motion::writeClipJson(take.m_clip));
            !written) {
            return Result::failure(written.error());
        }
        report["takes"].push_back(toJson(take, file));
        outcome.m_output.push_back(
            file.string() + ": " + std::to_string(Motion::frameCount(take.m_clip)) + " frames from seed " +
            std::to_string(take.m_seed));
        for (const std::string& warning : warningsOf(take)) {
            outcome.m_errors.push_back(file.string() + ": warning: " + warning);
        }
    }
    const ToolResult<void> written = Common::writeFileText(job.m_stem + ".report.json", report.dump(4) + "\n");
    return written ? Result::success(std::move(outcome)) : Result::failure(written.error());
}

}  // namespace

CommandOutcome runGenerate(const Command& command) {
    CommandOutcome outcome;
    const auto fail = [&](std::string message) {
        outcome.m_errors.push_back(std::move(message));
        outcome.m_exitCode = 1;
    };
    std::vector<std::pair<std::filesystem::path, ToolResult<Job>>> jobs;
    for (const std::filesystem::path& path : command.m_specs) {
        jobs.emplace_back(path, readJob(path));
    }
    if (command.m_prompt) {
        jobs.emplace_back(*command.m_output, ToolResult<Job>::success(jobOf(command)));
    }
    ToolResult<ModelShelf> shelf = ModelShelf::create(command);
    if (!shelf) {
        fail(describe(*command.m_anny, shelf.error()));
        return outcome;
    }
    for (const auto& [path, job] : jobs) {
        const ToolResult<CommandOutcome> ran =
            job ? runJob(job.value(), shelf.value()) : ToolResult<CommandOutcome>::failure(job.error());
        if (!ran) {
            fail(describe(path, ran.error()));
            continue;
        }
        outcome.m_output.insert(outcome.m_output.end(), ran.value().m_output.begin(), ran.value().m_output.end());
        outcome.m_errors.insert(outcome.m_errors.end(), ran.value().m_errors.begin(), ran.value().m_errors.end());
    }
    return outcome;
}

CommandOutcome runFetchModel(const Command& command) {
    const std::string name = command.m_specs.front().string();
    const auto fetch = [&]() -> ToolResult<MotionModel::ModelFiles> {
        using Result = ToolResult<MotionModel::ModelFiles>;
        const auto models = MotionModel::publishedModels();
        if (!models) {
            return Result::failure(models.error());
        }
        const ToolResult<MotionModel::PublishedModel> model = MotionModel::findPublished(models.value(), name);
        if (!model) {
            return Result::failure(model.error());
        }
        const ToolResult<std::filesystem::path> cache = MotionModel::modelCache();
        if (!cache) {
            return Result::failure(cache.error());
        }
        MotionModel::CurlDownloader curl;
        return MotionModel::fetchModel(model.value(), cache.value(), curl);
    };
    const ToolResult<MotionModel::ModelFiles> files = fetch();
    CommandOutcome outcome;
    if (files) {
        outcome.m_output.push_back(name + ": in " + files.value().m_motion.parent_path().string());
    } else {
        outcome.m_errors.push_back(describe(name, files.error()));
        outcome.m_exitCode = 1;
    }
    return outcome;
}

}  // namespace MakersDozen::Tools::Cli
