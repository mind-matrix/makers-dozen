#include "MotionCommands.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/AsfAmcReader.h"
#include "MakersDozen/Tools/Motion/BvhReader.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionDataset.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/TakePreparation.h"

namespace MakersDozen::Tools::Cli {

namespace {

using Common::ToolResult;

constexpr std::string_view MANIFEST_FILE = "manifest.json";
constexpr std::string_view CAPTIONS_FILE = "captions.json";
constexpr std::string_view MIRROR_SUFFIX = "_mirror";

std::string describe(const std::filesystem::path& path, const Common::ToolError& error) {
    return path.string() + ": " + std::string(Common::toolErrorCodeName(error.m_code)) + ": " + error.m_message;
}

CommandOutcome failed(std::string message) {
    CommandOutcome outcome;
    outcome.m_errors.push_back(std::move(message));
    outcome.m_exitCode = 1;
    return outcome;
}

/// Reads and parses the file at `path` with `parse`, naming the file in a failure.
template <typename Parse>
auto loadFile(const std::filesystem::path& path, Parse parse) -> decltype(parse(std::string_view{})) {
    using Result = decltype(parse(std::string_view{}));
    ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return Result::failure(text.error());
    }
    return parse(text.value());
}

ToolResult<void> writeText(const std::filesystem::path& path, std::string_view text) {
    return Common::writeFileText(path, text);
}

/// The take in `path`: a BVH file, or an AMC file with its subject's ASF skeleton (`asf`, or `<subject>.asf` beside
/// it, the subject being the name up to its first `_`).
ToolResult<Motion::MotionTake> readTake(
    const std::filesystem::path& path,
    const Motion::MotionSource& source,
    const std::optional<std::filesystem::path>& asf) {
    const std::string extension = path.extension().string();
    if (source.m_format == Motion::TakeFormat::BVH) {
        if (extension != ".bvh") {
            return Common::toolFailure<Motion::MotionTake>(
                Common::ToolErrorCode::INVALID_ARGUMENT, "source " + source.m_id + " takes .bvh files");
        }
        return loadFile(path, [](std::string_view text) { return Motion::readBvh(text); });
    }
    if (extension != ".amc") {
        return Common::toolFailure<Motion::MotionTake>(
            Common::ToolErrorCode::INVALID_ARGUMENT, "source " + source.m_id + " takes .amc files");
    }
    const std::string stem = path.stem().string();
    const std::filesystem::path skeletonPath =
        asf.value_or(path.parent_path() / (stem.substr(0, stem.find('_')) + ".asf"));
    ToolResult<std::string> skeleton = Common::readFileText(skeletonPath);
    if (!skeleton) {
        return Common::toolFailure<Motion::MotionTake>(
            skeleton.error().m_code, describe(skeletonPath, skeleton.error()));
    }
    const double frameSeconds = source.m_frameSeconds.value_or(0.0);
    return loadFile(
        path, [&](std::string_view amc) { return Motion::readAsfAmc(skeleton.value(), amc, frameSeconds); });
}

CommandOutcome listBones(const std::filesystem::path& path) {
    const std::string extension = path.extension().string();
    ToolResult<Motion::MotionTake> take = Common::toolFailure<Motion::MotionTake>(
        Common::ToolErrorCode::INVALID_ARGUMENT, "md motion bones reads .bvh and .asf files");
    if (extension == ".bvh") {
        take = loadFile(path, [](std::string_view text) { return Motion::readBvh(text); });
    } else if (extension == ".asf") {
        take = loadFile(path, [](std::string_view text) { return Motion::readAsfAmc(text, "", 1.0); });
    }
    if (!take) {
        return failed(describe(path, take.error()));
    }
    CommandOutcome outcome;
    const Motion::SourceSkeleton& skeleton = take.value().m_skeleton;
    for (std::size_t joint = 0; joint < skeleton.m_names.size(); ++joint) {
        const std::int32_t parent = skeleton.m_parents[joint];
        outcome.m_output.push_back(
            skeleton.m_names[joint] +
            (parent < 0 ? std::string(" (root)") : " <- " + skeleton.m_names[static_cast<std::size_t>(parent)]));
    }
    return outcome;
}

/// The manifest in `dataset`, or an empty one for `canonical` when there is none yet. Fails when the existing one was
/// made for other bones.
ToolResult<Motion::DatasetManifest> openManifest(
    const std::filesystem::path& dataset,
    const Motion::ClipSkeleton& canonical) {
    const std::filesystem::path path = dataset / MANIFEST_FILE;
    if (!std::filesystem::exists(path)) {
        Motion::DatasetManifest manifest;
        manifest.m_featureWidth =
            static_cast<std::uint32_t>(Motion::WorldFeatureLayout::width(canonical.m_names.size()));
        manifest.m_bones = canonical.m_names;
        return ToolResult<Motion::DatasetManifest>::success(std::move(manifest));
    }
    ToolResult<Motion::DatasetManifest> manifest =
        loadFile(path, [](std::string_view text) { return Motion::parseManifestJson(text); });
    if (manifest && manifest.value().m_bones != canonical.m_names) {
        return Common::toolFailure<Motion::DatasetManifest>(
            Common::ToolErrorCode::INVALID_DATA, path.string() + " was made for other bones than this model's");
    }
    return manifest;
}

/// The captions file in `dataset`, or none when there is none yet.
ToolResult<std::vector<Motion::SegmentCaptions>> openCaptions(const std::filesystem::path& dataset) {
    const std::filesystem::path path = dataset / CAPTIONS_FILE;
    if (!std::filesystem::exists(path)) {
        return ToolResult<std::vector<Motion::SegmentCaptions>>::success({});
    }
    return loadFile(path, [](std::string_view text) { return Motion::parseCaptionsJson(text); });
}

/// Writes the manifest and captions file to `dataset`, sorted by segment so that a rerun gives the same files.
ToolResult<void> saveDataset(
    const std::filesystem::path& dataset,
    Motion::DatasetManifest& manifest,
    std::vector<Motion::SegmentCaptions>& captions) {
    std::ranges::sort(manifest.m_entries, {}, &Motion::ManifestEntry::m_segment);
    std::ranges::sort(captions, {}, &Motion::SegmentCaptions::m_segment);
    if (ToolResult<void> written = writeText(dataset / MANIFEST_FILE, Motion::writeManifestJson(manifest)); !written) {
        return written;
    }
    return writeText(dataset / CAPTIONS_FILE, Motion::writeCaptionsJson(captions));
}

CommandOutcome prepare(const Command& command) {
    ToolResult<std::unique_ptr<Character::AnnyModel>> model = Character::AnnyModel::create(*command.m_anny);
    if (!model) {
        return failed(describe(*command.m_anny, model.error()));
    }
    ToolResult<Motion::ClipSkeleton> canonical = Motion::canonicalSkeleton(*model.value());
    if (!canonical) {
        return failed(describe(*command.m_anny, canonical.error()));
    }
    ToolResult<Motion::MotionSource> source =
        loadFile(*command.m_source, [](std::string_view text) { return Motion::parseMotionSource(text); });
    if (!source) {
        return failed(describe(*command.m_source, source.error()));
    }
    const std::filesystem::path& dataset = *command.m_dataset;
    ToolResult<Motion::DatasetManifest> manifest = openManifest(dataset, canonical.value());
    if (!manifest) {
        return failed(describe(dataset / MANIFEST_FILE, manifest.error()));
    }
    ToolResult<std::vector<Motion::SegmentCaptions>> captions = openCaptions(dataset);
    if (!captions) {
        return failed(describe(dataset / CAPTIONS_FILE, captions.error()));
    }
    const std::string& sourceId = source.value().m_id;

    CommandOutcome outcome;
    for (const std::filesystem::path& path : command.m_specs) {
        ToolResult<Motion::MotionTake> take = readTake(path, source.value(), command.m_asf);
        if (!take) {
            outcome.m_errors.push_back(describe(path, take.error()));
            outcome.m_exitCode = 1;
            continue;
        }
        const std::string takeName = path.stem().string();
        ToolResult<Motion::PreparedTake> prepared =
            Motion::prepareTake(take.value(), source.value(), canonical.value(), takeName);
        if (!prepared) {
            outcome.m_errors.push_back(describe(path, prepared.error()));
            outcome.m_exitCode = 1;
            continue;
        }
        // A take prepared again replaces what it gave before.
        std::erase_if(manifest.value().m_entries, [&](const Motion::ManifestEntry& entry) {
            return entry.m_provenance.m_source == sourceId && entry.m_provenance.m_take == takeName;
        });
        if (prepared.value().m_dropped) {
            outcome.m_output.push_back(path.string() + ": dropped: " + *prepared.value().m_dropped);
            continue;
        }
        const Motion::DatasetSplit split = Motion::splitForTake(sourceId, takeName);
        bool writeFailed = false;
        for (const Motion::MotionClip& clip : prepared.value().m_segments) {
            const std::string segment = sourceId + "/" + clip.m_name;
            Motion::ManifestEntry entry{
                .m_segment = segment,
                .m_clipFile = "clips/" + segment + ".clip.json",
                .m_featureFile = "features/" + segment + ".npy",
                .m_provenance = clip.m_provenance,
                .m_split = split,
                .m_mirrorOf = std::nullopt,
                .m_frames = static_cast<std::uint32_t>(Motion::frameCount(clip)),
                .m_captions = {}};
            if (clip.m_mirrored) {
                entry.m_mirrorOf = segment.substr(0, segment.size() - MIRROR_SUFFIX.size());
            } else if (
                std::ranges::find(captions.value(), segment, &Motion::SegmentCaptions::m_segment) ==
                captions.value().end()) {
                captions.value().push_back(Motion::SegmentCaptions{segment, {}});
            }
            const std::vector<std::byte> features = Motion::writeNpy(Motion::worldFeatures(clip));
            ToolResult<void> written = writeText(dataset / entry.m_clipFile, Motion::writeClipJson(clip));
            if (written) {
                written = Common::writeFileBytes(dataset / entry.m_featureFile, features);
            }
            if (!written) {
                outcome.m_errors.push_back(describe(path, written.error()));
                outcome.m_exitCode = 1;
                writeFailed = true;
                break;
            }
            manifest.value().m_entries.push_back(std::move(entry));
        }
        if (!writeFailed) {
            outcome.m_output.push_back(
                path.string() + ": " + std::to_string(prepared.value().m_segments.size() / 2) + " segments (" +
                std::string(Motion::datasetSplitName(split)) + ")");
        }
    }
    const std::vector<std::string> uncaptioned = Motion::attachCaptions(manifest.value(), captions.value());
    if (ToolResult<void> saved = saveDataset(dataset, manifest.value(), captions.value()); !saved) {
        outcome.m_errors.push_back(describe(dataset, saved.error()));
        outcome.m_exitCode = 1;
        return outcome;
    }
    outcome.m_output.push_back(
        std::to_string(manifest.value().m_entries.size()) + " segments in the dataset, " +
        std::to_string(uncaptioned.size()) + " without captions");
    return outcome;
}

CommandOutcome attach(const Command& command) {
    const std::filesystem::path& dataset = *command.m_dataset;
    ToolResult<Motion::DatasetManifest> manifest =
        loadFile(dataset / MANIFEST_FILE, [](std::string_view text) { return Motion::parseManifestJson(text); });
    if (!manifest) {
        return failed(describe(dataset / MANIFEST_FILE, manifest.error()));
    }
    ToolResult<std::vector<Motion::SegmentCaptions>> captions = openCaptions(dataset);
    if (!captions) {
        return failed(describe(dataset / CAPTIONS_FILE, captions.error()));
    }
    const std::vector<std::string> uncaptioned = Motion::attachCaptions(manifest.value(), captions.value());
    if (ToolResult<void> saved = saveDataset(dataset, manifest.value(), captions.value()); !saved) {
        return failed(describe(dataset, saved.error()));
    }
    CommandOutcome outcome;
    for (const std::string& segment : uncaptioned) {
        outcome.m_output.push_back(segment + ": no captions yet");
    }
    outcome.m_output.push_back(
        std::to_string(manifest.value().m_entries.size() - uncaptioned.size()) + " of " +
        std::to_string(manifest.value().m_entries.size()) + " segments have captions");
    return outcome;
}

/// The two bodies `md motion check` fits every clip to: the shortest and the tallest.
struct TestBody {
    std::string_view m_name;
    double m_height;
};
constexpr std::array<TestBody, 2> TEST_BODIES = {{{"short", 0.0}, {"tall", 1.0}}};

CommandOutcome check(const Command& command) {
    ToolResult<std::unique_ptr<Character::AnnyModel>> model = Character::AnnyModel::create(*command.m_anny);
    if (!model) {
        return failed(describe(*command.m_anny, model.error()));
    }
    std::vector<Character::Skeleton> bodies;
    for (const TestBody& body : TEST_BODIES) {
        Character::Phenotype phenotype;
        phenotype.m_height = body.m_height;
        ToolResult<Character::Skeleton> skeleton = Motion::annySkeleton(*model.value(), phenotype);
        if (!skeleton) {
            return failed(describe(*command.m_anny, skeleton.error()));
        }
        bodies.push_back(std::move(skeleton).value());
    }
    const std::filesystem::path& dataset = *command.m_dataset;
    ToolResult<Motion::DatasetManifest> manifest =
        loadFile(dataset / MANIFEST_FILE, [](std::string_view text) { return Motion::parseManifestJson(text); });
    if (!manifest) {
        return failed(describe(dataset / MANIFEST_FILE, manifest.error()));
    }

    CommandOutcome outcome;
    for (std::string& problem : Motion::manifestProblems(manifest.value())) {
        outcome.m_errors.push_back(std::move(problem));
    }
    std::map<Motion::DatasetSplit, std::pair<std::size_t, double>> totals;
    const double frameSeconds = manifest.value().m_frameSeconds;
    for (const Motion::ManifestEntry& entry : manifest.value().m_entries) {
        auto& [segments, seconds] = totals[entry.m_split];
        ++segments;
        seconds += static_cast<double>(entry.m_frames) * frameSeconds;
        if (!std::filesystem::is_regular_file(dataset / entry.m_featureFile)) {
            outcome.m_errors.push_back(entry.m_segment + ": its feature file " + entry.m_featureFile + " is missing");
        }
        ToolResult<Motion::MotionClip> clip =
            loadFile(dataset / entry.m_clipFile, [](std::string_view text) { return Motion::parseClipJson(text); });
        if (!clip) {
            outcome.m_errors.push_back(describe(dataset / entry.m_clipFile, clip.error()));
            continue;
        }
        if (Motion::frameCount(clip.value()) != entry.m_frames) {
            outcome.m_errors.push_back(entry.m_segment + ": the manifest and its clip differ in length");
        }
        for (std::size_t body = 0; body < bodies.size(); ++body) {
            ToolResult<Motion::FittedClip> fitted = Motion::fitClip(clip.value(), bodies[body]);
            if (!fitted) {
                outcome.m_errors.push_back(describe(dataset / entry.m_clipFile, fitted.error()));
                continue;
            }
            const double drift = Motion::measureFootSlide(fitted.value(), bodies[body]).m_maximumDrift;
            if (drift > MAXIMUM_FOOT_DRIFT) {
                std::array<char, 32> centimetres{};
                std::snprintf(centimetres.data(), centimetres.size(), "%.1f", drift * 100.0);
                outcome.m_errors.push_back(
                    entry.m_segment + ": a foot slides " + centimetres.data() + " cm on the " +
                    std::string(TEST_BODIES[body].m_name) + " body");
            }
        }
    }
    for (const auto& [split, total] : totals) {
        std::array<char, 32> hours{};
        std::snprintf(hours.data(), hours.size(), "%.2f", total.second / 3600.0);
        outcome.m_output.push_back(
            std::string(Motion::datasetSplitName(split)) + ": " + std::to_string(total.first) + " segments, " +
            hours.data() + " hours");
    }
    if (!outcome.m_errors.empty()) {
        outcome.m_exitCode = 1;
    } else {
        outcome.m_output.push_back("the dataset is ready to train on");
    }
    return outcome;
}

}  // namespace

CommandOutcome runMotionCommand(const Command& command) {
    switch (command.m_kind) {
        case CommandKind::MOTION_BONES:
            return listBones(command.m_specs.front());
        case CommandKind::MOTION_PREPARE:
            return prepare(command);
        case CommandKind::MOTION_CAPTIONS:
            return attach(command);
        case CommandKind::MOTION_CHECK:
            return check(command);
        case CommandKind::HELP:
        case CommandKind::VERSION:
        case CommandKind::VALIDATE:
        case CommandKind::BUILD:
        case CommandKind::MOTION_CHECK_PHYSICS:
            break;
    }
    return failed("not a motion command");
}

}  // namespace MakersDozen::Tools::Cli
