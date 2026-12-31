#include "MotionCommands.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/AsfAmcReader.h"
#include "MakersDozen/Tools/Motion/BvhReader.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/FbxReader.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionDataset.h"
#include "MakersDozen/Tools/Motion/MotionDigest.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/TakePreparation.h"

namespace MakersDozen::Tools::Cli {

namespace {

using Common::ToolResult;

constexpr std::string_view MANIFEST_FILE = "manifest.json";
constexpr std::string_view CAPTIONS_FILE = "captions.json";
constexpr std::string_view DIGEST_FILE = "digest.json";
constexpr std::uint32_t DIGEST_FORMAT_VERSION = 1;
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

/// What a take of `format` is called, with its dot.
std::string_view takeExtension(Motion::TakeFormat format) {
    switch (format) {
        case Motion::TakeFormat::BVH:
            return ".bvh";
        case Motion::TakeFormat::ASF_AMC:
            return ".amc";
        case Motion::TakeFormat::FBX:
            return ".fbx";
    }
    return "";
}

/// The take in the FBX file `path`, with the rest pose of the file `rest` when there is one.
ToolResult<Motion::MotionTake> readFbxFile(
    const std::filesystem::path& path,
    const std::optional<std::filesystem::path>& rest = std::nullopt) {
    using Result = ToolResult<Motion::MotionTake>;
    const ToolResult<std::vector<std::byte>> bytes = Common::readFileBytes(path);
    if (!bytes) {
        return Result::failure(bytes.error());
    }
    if (!rest) {
        return Motion::readFbx(bytes.value());
    }
    const ToolResult<std::vector<std::byte>> restBytes = Common::readFileBytes(*rest);
    if (!restBytes) {
        return Common::toolFailure<Motion::MotionTake>(restBytes.error().m_code, describe(*rest, restBytes.error()));
    }
    return Motion::readFbx(bytes.value(), restBytes.value());
}

/// The take in `path`: a BVH or FBX file, the latter with the source's rest take beside it, or an AMC file with its
/// subject's ASF skeleton (`asf`, or `<subject>.asf` beside it, the subject being the name up to its first `_`).
ToolResult<Motion::MotionTake> readTake(
    const std::filesystem::path& path,
    const Motion::MotionSource& source,
    const std::optional<std::filesystem::path>& asf) {
    const std::string_view extension = takeExtension(source.m_format);
    if (path.extension() != extension) {
        return Common::toolFailure<Motion::MotionTake>(
            Common::ToolErrorCode::INVALID_ARGUMENT,
            "source " + source.m_id + " takes " + std::string(extension) + " files");
    }
    if (source.m_format == Motion::TakeFormat::BVH) {
        return loadFile(path, [](std::string_view text) { return Motion::readBvh(text); });
    }
    if (source.m_format == Motion::TakeFormat::FBX) {
        std::optional<std::filesystem::path> rest;
        if (source.m_restTake) {
            rest = path.parent_path() / (*source.m_restTake + std::string(extension));
        }
        return readFbxFile(path, rest);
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
        Common::ToolErrorCode::INVALID_ARGUMENT, "md motion bones reads .bvh, .fbx and .asf files");
    if (extension == ".bvh") {
        take = loadFile(path, [](std::string_view text) { return Motion::readBvh(text); });
    } else if (extension == ".fbx") {
        take = readFbxFile(path);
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
    std::ranges::sort(manifest.m_sources, {}, &Motion::ManifestSource::m_id);
    std::ranges::sort(
        manifest.m_takes, {}, [](const Motion::ManifestTake& take) { return std::pair(take.m_source, take.m_take); });
    std::ranges::sort(captions, {}, &Motion::SegmentCaptions::m_segment);
    if (ToolResult<void> written = writeText(dataset / MANIFEST_FILE, Motion::writeManifestJson(manifest)); !written) {
        return written;
    }
    return writeText(dataset / CAPTIONS_FILE, Motion::writeCaptionsJson(captions));
}

/// What preparing a dataset works on: the canonical skeleton, the source, and what the dataset holds so far.
struct Preparation {
    Motion::ClipSkeleton m_canonical;
    Motion::ClipLimits m_limits;
    Motion::MotionSource m_source;
    std::filesystem::path m_dataset;
    Motion::DatasetManifest m_manifest;
    std::vector<Motion::SegmentCaptions> m_captions;
    Motion::PreparationOptions m_options;
};

/// What the manifest says of every segment of a take.
struct TakeLabels {
    Motion::DatasetSplit m_split = Motion::DatasetSplit::TRAINING;
    std::optional<std::string> m_performer;
    std::optional<std::string> m_style;
};

/// Writes `clip`'s files and adds it to the manifest, and to the captions file when it is new and not a mirror image.
ToolResult<void> addSegment(const Motion::MotionClip& clip, const TakeLabels& labels, Preparation& preparation) {
    const std::string segment = preparation.m_source.m_id + "/" + clip.m_name;
    Motion::ManifestEntry entry{
        .m_segment = segment,
        .m_clipFile = "clips/" + segment + ".clip.json",
        .m_featureFile = "features/" + segment + ".npy",
        .m_provenance = clip.m_provenance,
        .m_split = labels.m_split,
        .m_mirrorOf = std::nullopt,
        .m_frames = static_cast<std::uint32_t>(Motion::frameCount(clip)),
        .m_captions = {},
        .m_performer = labels.m_performer,
        .m_style = labels.m_style};
    std::vector<Motion::SegmentCaptions>& captions = preparation.m_captions;
    if (clip.m_mirrored) {
        entry.m_mirrorOf = segment.substr(0, segment.size() - MIRROR_SUFFIX.size());
    } else if (std::ranges::find(captions, segment, &Motion::SegmentCaptions::m_segment) == captions.end()) {
        captions.push_back(Motion::SegmentCaptions{segment, {}});
    }
    const std::filesystem::path& dataset = preparation.m_dataset;
    if (ToolResult<void> written = writeText(dataset / entry.m_clipFile, Motion::writeClipJson(clip)); !written) {
        return written;
    }
    const std::vector<std::byte> features = Motion::writeNpy(Motion::worldFeatures(clip));
    if (ToolResult<void> written = Common::writeFileBytes(dataset / entry.m_featureFile, features); !written) {
        return written;
    }
    preparation.m_manifest.m_entries.push_back(std::move(entry));
    return ToolResult<void>::success();
}

/// Prepares the take in `path` and returns what became of it.
ToolResult<std::string> prepareFile(
    const std::filesystem::path& path,
    const std::optional<std::filesystem::path>& asf,
    Preparation& preparation) {
    const Motion::MotionSource& source = preparation.m_source;
    ToolResult<Motion::MotionTake> take = readTake(path, source, asf);
    if (!take) {
        return ToolResult<std::string>::failure(take.error());
    }
    const std::string name = Motion::takeName(source, path);
    const std::optional<std::string> excluded = Motion::exclusionReason(source, name);
    Motion::PreparedTake prepared;
    if (excluded) {
        prepared.m_readSeconds = static_cast<double>(Motion::frameCount(take.value())) * take.value().m_frameSeconds;
        prepared.m_lost.push_back(Motion::LostTime{"excluded, " + *excluded, prepared.m_readSeconds});
    } else {
        ToolResult<Motion::PreparedTake> result = Motion::prepareTake(
            take.value(), source, preparation.m_canonical, preparation.m_limits, name, preparation.m_options);
        if (!result) {
            return ToolResult<std::string>::failure(result.error());
        }
        prepared = std::move(result).value();
    }
    Motion::DatasetManifest& manifest = preparation.m_manifest;
    std::erase_if(manifest.m_entries, [&](const Motion::ManifestEntry& entry) {
        return entry.m_provenance.m_source == source.m_id && entry.m_provenance.m_take == name;
    });
    std::erase_if(manifest.m_takes, [&](const Motion::ManifestTake& entry) {
        return entry.m_source == source.m_id && entry.m_take == name;
    });
    manifest.m_takes.push_back(Motion::ManifestTake{
        source.m_id, name, Motion::takeAction(source, name), prepared.m_readSeconds, prepared.m_lost});
    TakeLabels labels;
    labels.m_performer = Motion::takePerformer(source, name);
    labels.m_style = Motion::takeStyle(source, name);
    labels.m_split = Motion::splitForTake(source.m_id, labels.m_performer.value_or(name));
    for (const Motion::MotionClip& clip : prepared.m_segments) {
        if (ToolResult<void> added = addSegment(clip, labels, preparation); !added) {
            return ToolResult<std::string>::failure(added.error());
        }
    }
    if (excluded) {
        return ToolResult<std::string>::success("excluded: " + *excluded);
    }
    if (prepared.m_dropped) {
        return ToolResult<std::string>::success("dropped: " + *prepared.m_dropped);
    }
    return ToolResult<std::string>::success(
        std::to_string(prepared.m_segments.size() / 2) + " segments (" +
        std::string(Motion::datasetSplitName(labels.m_split)) + ")");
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
    ToolResult<Motion::ClipLimits> limits = Motion::canonicalLimits(*model.value());
    if (!limits) {
        return failed(limits.error().m_message);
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
    Preparation preparation{
        std::move(canonical).value(),
        std::move(limits).value(),
        std::move(source).value(),
        dataset,
        std::move(manifest).value(),
        std::move(captions).value(),
        {}};
    double& longest = preparation.m_options.m_segments.m_maximumSeconds;
    longest = command.m_longest.value_or(longest);
    std::vector<Motion::ManifestSource>& sources = preparation.m_manifest.m_sources;
    const Motion::MotionSource& from = preparation.m_source;
    std::erase_if(sources, [&](const Motion::ManifestSource& known) { return known.m_id == from.m_id; });
    sources.push_back(Motion::ManifestSource{from.m_id, from.m_licence, from.m_attribution, from.m_terms});

    CommandOutcome outcome;
    for (const std::filesystem::path& path : command.m_specs) {
        ToolResult<std::string> done = prepareFile(path, command.m_asf, preparation);
        if (done) {
            outcome.m_output.push_back(path.string() + ": " + done.value());
        } else {
            outcome.m_errors.push_back(describe(path, done.error()));
            outcome.m_exitCode = 1;
        }
    }
    const std::vector<std::string> uncaptioned = Motion::attachCaptions(preparation.m_manifest, preparation.m_captions);
    if (ToolResult<void> saved = saveDataset(dataset, preparation.m_manifest, preparation.m_captions); !saved) {
        outcome.m_errors.push_back(describe(dataset, saved.error()));
        outcome.m_exitCode = 1;
        return outcome;
    }
    std::ranges::move(Motion::hoursAudit(preparation.m_manifest), std::back_inserter(outcome.m_output));
    outcome.m_output.push_back(
        std::to_string(preparation.m_manifest.m_entries.size()) + " segments in the dataset, " +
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

nlohmann::json digestJson(const Motion::MotionDigest& digest) {
    nlohmann::json phases = nlohmann::json::array();
    for (const Motion::MotionPhase& phase : digest.m_phases) {
        phases.push_back(nlohmann::json{
            {"first", phase.m_first},
            {"last", phase.m_last},
            {"gait", Motion::gaitName(phase.m_gait)},
            {"direction", Motion::directionName(phase.m_direction)},
            {"turn", phase.m_turn}});
    }
    nlohmann::json item{
        {"seconds", digest.m_seconds},
        {"speed", digest.m_speed},
        {"travelled", nlohmann::json::object()},
        {"turn", digest.m_turn},
        {"turnedTo", digest.m_turnedTo},
        {"stepsPerSecond", digest.m_stepsPerSecond},
        {"longestFlight", digest.m_longestFlight},
        {"flightShare", digest.m_flightShare},
        {"highestHand", digest.m_highestHand},
        {"handTravel", digest.m_handTravel},
        {"footTravel", digest.m_footTravel},
        {"lowestHips", digest.m_lowestHips},
        {"footClearance", digest.m_footClearance},
        {"startPosture", Motion::postureName(digest.m_startPosture)},
        {"endPosture", Motion::postureName(digest.m_endPosture)},
        {"phases", std::move(phases)},
        {"text", Motion::digestText(digest)}};
    for (std::size_t way = 0; way < digest.m_travelled.size(); ++way) {
        item["travelled"][Motion::directionName(static_cast<Motion::Direction>(way))] = digest.m_travelled[way];
    }
    if (digest.m_firstFoot) {
        item["firstFoot"] = *digest.m_firstFoot == Motion::Side::LEFT ? "left" : "right";
    }
    return item;
}

/// Adds what the captions of `entry` say that `digest` contradicts to `problems`, a sentence each.
void addDisagreements(
    const Motion::ManifestEntry& entry,
    const Motion::MotionDigest& digest,
    std::vector<std::string>& problems) {
    for (std::size_t i = 0; i < entry.m_captions.size(); ++i) {
        for (const std::string& problem : Motion::captionDisagreements(entry.m_captions[i].m_text, digest)) {
            problems.push_back(entry.m_segment + " caption " + std::to_string(i + 1) + ": " + problem);
        }
    }
}

CommandOutcome digest(const Command& command) {
    const std::filesystem::path& dataset = *command.m_dataset;
    ToolResult<Motion::DatasetManifest> manifest =
        loadFile(dataset / MANIFEST_FILE, [](std::string_view text) { return Motion::parseManifestJson(text); });
    if (!manifest) {
        return failed(describe(dataset / MANIFEST_FILE, manifest.error()));
    }
    CommandOutcome outcome;
    nlohmann::json segments = nlohmann::json::object();
    for (const Motion::ManifestEntry& entry : manifest.value().m_entries) {
        const std::filesystem::path path = dataset / entry.m_clipFile;
        ToolResult<Motion::MotionClip> clip =
            loadFile(path, [](std::string_view text) { return Motion::parseClipJson(text); });
        ToolResult<Motion::MotionDigest> facts =
            clip ? Motion::clipDigest(clip.value()) : ToolResult<Motion::MotionDigest>::failure(clip.error());
        if (!facts) {
            outcome.m_errors.push_back(describe(path, facts.error()));
            outcome.m_exitCode = 1;
            continue;
        }
        nlohmann::json disagreements = nlohmann::json::object();
        for (const Motion::Caption& caption : entry.m_captions) {
            const std::vector<std::string> problems = Motion::captionDisagreements(caption.m_text, facts.value());
            if (!problems.empty()) {
                disagreements[caption.m_text] = problems;
            }
        }
        nlohmann::json item = digestJson(facts.value());
        item["backwardFeet"] = Motion::backwardFeet(clip.value());
        item["disagreements"] = std::move(disagreements);
        segments[entry.m_segment] = std::move(item);
    }
    const std::size_t count = segments.size();
    const nlohmann::json file{{"formatVersion", DIGEST_FORMAT_VERSION}, {"segments", std::move(segments)}};
    if (ToolResult<void> written = writeText(dataset / DIGEST_FILE, file.dump(1) + "\n"); !written) {
        return failed(describe(dataset / DIGEST_FILE, written.error()));
    }
    outcome.m_output.push_back(std::to_string(count) + " segments in " + (dataset / DIGEST_FILE).string());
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
        if (const ToolResult<Motion::MotionDigest> facts = Motion::clipDigest(clip.value())) {
            addDisagreements(entry, facts.value(), outcome.m_errors);
        } else {
            outcome.m_errors.push_back(describe(dataset / entry.m_clipFile, facts.error()));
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
        case CommandKind::MOTION_DIGEST:
            return digest(command);
        case CommandKind::MOTION_CHECK:
            return check(command);
        case CommandKind::HELP:
        case CommandKind::VERSION:
        case CommandKind::VALIDATE:
        case CommandKind::BUILD:
        case CommandKind::MOTION_CHECK_PHYSICS:
        case CommandKind::MOTION_GENERATE:
        case CommandKind::MOTION_FETCH_MODEL:
            break;
    }
    return failed("not a motion command");
}

}  // namespace MakersDozen::Tools::Cli
