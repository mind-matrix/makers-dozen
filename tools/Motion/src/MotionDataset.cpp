#include "MakersDozen/Tools/Motion/MotionDataset.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <map>
#include <nlohmann/json.hpp>
#include <utility>

#include "MakersDozen/Tools/Motion/MotionFeatures.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Json = nlohmann::json;

constexpr std::uint32_t FNV_OFFSET = 2166136261u;
constexpr std::uint32_t FNV_PRIME = 16777619u;
constexpr std::uint32_t SPLIT_BUCKETS = 100;
constexpr std::uint32_t TRAINING_BUCKETS = 80;
constexpr std::uint32_t VALIDATION_BUCKETS = 15;
constexpr double SECONDS_PER_HOUR = 3600.0;

struct WordSwap {
    std::string_view m_from;
    std::string_view m_to;
};

constexpr std::array<WordSwap, 10> MIRROR_WORDS = {{
    {"left", "right"},
    {"Left", "Right"},
    {"LEFT", "RIGHT"},
    {"right", "left"},
    {"Right", "Left"},
    {"RIGHT", "LEFT"},
    {"counter-clockwise", "clockwise"},
    {"counterclockwise", "clockwise"},
    {"anticlockwise", "clockwise"},
    {"clockwise", "counterclockwise"},
}};

struct NamedAuthor {
    CaptionAuthor m_author;
    std::string_view m_name;
};
constexpr std::array<NamedAuthor, 3> AUTHORS = {{
    {CaptionAuthor::PERSON, "person"},
    {CaptionAuthor::MODEL, "model"},
    {CaptionAuthor::TEMPLATE, "template"},
}};

bool isWordCharacter(char character) {
    return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '_';
}

Json captionJson(const Caption& caption) {
    Json item{
        {"text", caption.m_text},
        {"author", std::ranges::find(AUTHORS, caption.m_author, &NamedAuthor::m_author)->m_name},
        {"by", caption.m_by},
        {"reviewed", caption.m_reviewed}};
    if (caption.m_rewrites) {
        item["rewrites"] = *caption.m_rewrites;
    }
    return item;
}

/// Reads JSON whose shape a reader checks, failing with the first problem it names.
class DatasetReader final {
public:
    [[nodiscard]] bool failed() const noexcept {
        return !m_message.empty();
    }

    [[nodiscard]] const std::string& message() const noexcept {
        return m_message;
    }

    void fail(const std::string& path, const std::string& problem) {
        if (m_message.empty()) {
            m_message = path + " " + problem;
        }
    }

    const Json* field(const Json& object, const char* key, const std::string& path, Json::value_t type) {
        const auto found = object.find(key);
        const bool numeric = type == Json::value_t::number_float && found != object.end() && found->is_number();
        const bool unsignedNumber =
            type == Json::value_t::number_unsigned && found != object.end() && found->is_number_unsigned();
        if (found == object.end() || (!numeric && !unsignedNumber && found->type() != type)) {
            fail(path + "." + key, "is missing or has the wrong type");
            return nullptr;
        }
        return &*found;
    }

    std::string string(const Json& object, const char* key, const std::string& path) {
        const Json* value = field(object, key, path, Json::value_t::string);
        return value == nullptr ? std::string() : value->get<std::string>();
    }

    std::optional<std::string> optionalString(const Json& object, const char* key, const std::string& path) {
        return object.contains(key) ? std::optional<std::string>(string(object, key, path)) : std::nullopt;
    }

    double number(const Json& object, const char* key, const std::string& path) {
        const Json* value = field(object, key, path, Json::value_t::number_float);
        return value == nullptr ? 0.0 : value->get<double>();
    }

    /// The array `key` of `object`, checked to hold only objects; an empty one when it is not there or fails.
    const Json& objects(const Json& object, const char* key, const std::string& path) {
        static const Json NONE = Json::array();
        const Json* list = field(object, key, path, Json::value_t::array);
        if (list == nullptr) {
            return NONE;
        }
        if (!std::ranges::all_of(*list, [](const Json& item) { return item.is_object(); })) {
            fail(path + "." + key, "must hold objects");
            return NONE;
        }
        return *list;
    }

    std::optional<Caption> caption(const Json& value, const std::string& path) {
        if (!value.is_object()) {
            fail(path, "must be an object");
            return std::nullopt;
        }
        Caption caption;
        caption.m_text = string(value, "text", path);
        const std::string author = string(value, "author", path);
        caption.m_by = string(value, "by", path);
        const Json* reviewed = field(value, "reviewed", path, Json::value_t::boolean);
        if (failed()) {
            return std::nullopt;
        }
        const auto known = std::ranges::find(AUTHORS, std::string_view(author), &NamedAuthor::m_name);
        if (known == AUTHORS.end()) {
            fail(path + ".author", "must be person, model or template");
            return std::nullopt;
        }
        caption.m_author = known->m_author;
        caption.m_reviewed = reviewed->get<bool>();
        caption.m_rewrites = optionalString(value, "rewrites", path);
        if (failed()) {
            return std::nullopt;
        }
        return caption;
    }

    std::vector<Caption> captions(const Json& value, const std::string& path) {
        std::vector<Caption> captions;
        if (!value.is_array()) {
            fail(path, "must be an array of captions");
            return captions;
        }
        for (std::size_t i = 0; i < value.size() && !failed(); ++i) {
            if (auto read = caption(value[i], path + "[" + std::to_string(i) + "]")) {
                captions.push_back(std::move(*read));
            }
        }
        return captions;
    }

    void version(const Json& root, const std::string& path) {
        const Json* version = field(root, "formatVersion", path, Json::value_t::number_unsigned);
        if (version == nullptr) {
            return;
        }
        if (version->get<std::uint32_t>() < DATASET_FORMAT_VERSION) {
            fail(path + ".formatVersion", "is of an earlier version: run md motion prepare into a new directory");
        } else if (version->get<std::uint32_t>() != DATASET_FORMAT_VERSION) {
            fail(path + ".formatVersion", "must be " + std::to_string(DATASET_FORMAT_VERSION));
        }
    }

private:
    std::string m_message;
};

std::optional<DatasetSplit> parseSplit(std::string_view name) {
    for (const DatasetSplit split : {DatasetSplit::TRAINING, DatasetSplit::VALIDATION, DatasetSplit::TEST}) {
        if (datasetSplitName(split) == name) {
            return split;
        }
    }
    return std::nullopt;
}

std::string indexed(const std::string& path, std::size_t index) {
    return path + "[" + std::to_string(index) + "]";
}

void readSources(DatasetReader& reader, const Json& root, std::vector<ManifestSource>& sources) {
    const Json& items = reader.objects(root, "sources", "manifest");
    for (std::size_t i = 0; i < items.size() && !reader.failed(); ++i) {
        const std::string path = indexed("manifest.sources", i);
        ManifestSource source;
        source.m_id = reader.string(items[i], "id", path);
        source.m_licence = reader.string(items[i], "licence", path);
        source.m_attribution = reader.string(items[i], "attribution", path);
        const std::optional<SourceTerms> terms = parseSourceTerms(reader.string(items[i], "terms", path));
        if (!terms) {
            reader.fail(path + ".terms", "must be release, pending or demo");
            return;
        }
        source.m_terms = *terms;
        sources.push_back(std::move(source));
    }
}

void readTakes(DatasetReader& reader, const Json& root, std::vector<ManifestTake>& takes) {
    const Json& items = reader.objects(root, "takes", "manifest");
    for (std::size_t i = 0; i < items.size() && !reader.failed(); ++i) {
        const std::string path = indexed("manifest.takes", i);
        ManifestTake take;
        take.m_source = reader.string(items[i], "source", path);
        take.m_take = reader.string(items[i], "take", path);
        take.m_action = reader.string(items[i], "action", path);
        take.m_readSeconds = reader.number(items[i], "readSeconds", path);
        const Json& lost = reader.objects(items[i], "lost", path);
        for (std::size_t j = 0; j < lost.size() && !reader.failed(); ++j) {
            const std::string at = indexed(path + ".lost", j);
            take.m_lost.push_back(
                LostTime{reader.string(lost[j], "reason", at), reader.number(lost[j], "seconds", at)});
        }
        takes.push_back(std::move(take));
    }
}

void readEntries(DatasetReader& reader, const Json& root, std::vector<ManifestEntry>& entries) {
    const Json& items = reader.objects(root, "segments", "manifest");
    for (std::size_t i = 0; i < items.size() && !reader.failed(); ++i) {
        const std::string path = indexed("manifest.segments", i);
        const Json& item = items[i];
        ManifestEntry entry;
        entry.m_segment = reader.string(item, "segment", path);
        entry.m_clipFile = reader.string(item, "clip", path);
        entry.m_featureFile = reader.string(item, "features", path);
        entry.m_provenance.m_source = reader.string(item, "source", path);
        entry.m_provenance.m_take = reader.string(item, "take", path);
        entry.m_provenance.m_licence = reader.string(item, "licence", path);
        entry.m_provenance.m_attribution = reader.string(item, "attribution", path);
        entry.m_mirrorOf = reader.optionalString(item, "mirrorOf", path);
        entry.m_performer = reader.optionalString(item, "performer", path);
        entry.m_style = reader.optionalString(item, "style", path);
        const std::string split = reader.string(item, "split", path);
        const Json* frames = reader.field(item, "frames", path, Json::value_t::number_unsigned);
        const Json* captions = reader.field(item, "captions", path, Json::value_t::array);
        if (reader.failed()) {
            return;
        }
        const std::optional<DatasetSplit> parsedSplit = parseSplit(split);
        if (!parsedSplit) {
            reader.fail(path + ".split", "must be training, validation or test");
            return;
        }
        entry.m_split = *parsedSplit;
        entry.m_frames = frames->get<std::uint32_t>();
        entry.m_captions = reader.captions(*captions, path + ".captions");
        entries.push_back(std::move(entry));
    }
}

/// Adds up time by name, in seconds.
using TimeByName = std::map<std::string, double, std::less<>>;

std::string hours(double seconds) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.2f h", seconds / SECONDS_PER_HOUR);
    return text.data();
}

template <typename T>
ToolResult<T> invalidData(const std::string& message) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, message);
}

}  // namespace

std::string_view datasetSplitName(DatasetSplit split) noexcept {
    switch (split) {
        case DatasetSplit::TRAINING:
            return "training";
        case DatasetSplit::VALIDATION:
            return "validation";
        case DatasetSplit::TEST:
            return "test";
    }
    return "training";
}

DatasetSplit splitForTake(std::string_view source, std::string_view take) noexcept {
    std::uint32_t hash = FNV_OFFSET;
    const auto mix = [&hash](std::string_view text) {
        for (const char character : text) {
            hash ^= static_cast<std::uint8_t>(character);
            hash *= FNV_PRIME;
        }
    };
    mix(source);
    mix("/");
    mix(take);
    const std::uint32_t bucket = hash % SPLIT_BUCKETS;
    if (bucket < TRAINING_BUCKETS) {
        return DatasetSplit::TRAINING;
    }
    return bucket < TRAINING_BUCKETS + VALIDATION_BUCKETS ? DatasetSplit::VALIDATION : DatasetSplit::TEST;
}

std::string mirrorCaption(std::string_view caption) {
    std::string mirrored;
    std::size_t i = 0;
    while (i < caption.size()) {
        if (!isWordCharacter(caption[i])) {
            mirrored.push_back(caption[i++]);
            continue;
        }
        const std::string_view rest = caption.substr(i);
        const auto swap = std::ranges::find_if(MIRROR_WORDS, [&](const WordSwap& words) {
            const std::size_t length = words.m_from.size();
            return rest.starts_with(words.m_from) && (length == rest.size() || !isWordCharacter(rest[length]));
        });
        if (swap != MIRROR_WORDS.end()) {
            mirrored.append(swap->m_to);
            i += swap->m_from.size();
            continue;
        }
        while (i < caption.size() && isWordCharacter(caption[i])) {
            mirrored.push_back(caption[i++]);
        }
    }
    return mirrored;
}

std::vector<std::string> captionProblems(const SegmentCaptions& captions) {
    std::vector<std::string> problems;
    const std::string& name = captions.m_segment;
    if (captions.m_captions.size() < MINIMUM_CAPTIONS) {
        problems.push_back(
            name + " has " + std::to_string(captions.m_captions.size()) + " captions and needs " +
            std::to_string(MINIMUM_CAPTIONS));
    }
    const auto approved = [](const Caption& caption) { return !caption.m_rewrites && caption.m_reviewed; };
    if (std::ranges::none_of(captions.m_captions, approved)) {
        problems.push_back(name + " has no caption a person has approved");
    }
    for (std::size_t i = 0; i < captions.m_captions.size(); ++i) {
        const Caption& caption = captions.m_captions[i];
        const std::string which = name + " caption " + std::to_string(i + 1);
        if (std::ranges::all_of(caption.m_text, [](char c) { return std::isspace(static_cast<unsigned char>(c)); })) {
            problems.push_back(which + " is empty");
        }
        if (caption.m_rewrites) {
            const bool found = std::ranges::any_of(captions.m_captions, [&](const Caption& other) {
                return approved(other) && other.m_text == *caption.m_rewrites;
            });
            if (!found) {
                problems.push_back(which + " rewrites a caption no person has approved");
            }
        } else if (caption.m_author != CaptionAuthor::PERSON && !caption.m_reviewed) {
            problems.push_back(
                which + (caption.m_author == CaptionAuthor::MODEL ? " is a model's" : " comes from a template") +
                ", and no person has approved it");
        }
    }
    return problems;
}

std::string writeCaptionsJson(const std::vector<SegmentCaptions>& captions) {
    Json segments = Json::object();
    for (const SegmentCaptions& segment : captions) {
        Json list = Json::array();
        for (const Caption& caption : segment.m_captions) {
            list.push_back(captionJson(caption));
        }
        segments[segment.m_segment] = std::move(list);
    }
    return Json{{"formatVersion", DATASET_FORMAT_VERSION}, {"segments", std::move(segments)}}.dump(2) + "\n";
}

ToolResult<std::vector<SegmentCaptions>> parseCaptionsJson(std::string_view text) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return invalidData<std::vector<SegmentCaptions>>("the captions file is not a JSON object");
    }
    DatasetReader reader;
    reader.version(root, "captions");
    const Json* segments =
        reader.failed() ? nullptr : reader.field(root, "segments", "captions", Json::value_t::object);
    std::vector<SegmentCaptions> captions;
    if (segments != nullptr) {
        for (const auto& [name, list] : segments->items()) {
            captions.push_back(SegmentCaptions{name, reader.captions(list, "captions.segments." + name)});
            if (reader.failed()) {
                break;
            }
        }
    }
    if (reader.failed()) {
        return invalidData<std::vector<SegmentCaptions>>(reader.message());
    }
    return ToolResult<std::vector<SegmentCaptions>>::success(std::move(captions));
}

std::string writeManifestJson(const DatasetManifest& manifest) {
    Json entries = Json::array();
    for (const ManifestEntry& entry : manifest.m_entries) {
        Json captions = Json::array();
        for (const Caption& caption : entry.m_captions) {
            captions.push_back(captionJson(caption));
        }
        Json item{
            {"segment", entry.m_segment},
            {"clip", entry.m_clipFile},
            {"features", entry.m_featureFile},
            {"source", entry.m_provenance.m_source},
            {"take", entry.m_provenance.m_take},
            {"licence", entry.m_provenance.m_licence},
            {"attribution", entry.m_provenance.m_attribution},
            {"split", datasetSplitName(entry.m_split)},
            {"frames", entry.m_frames},
            {"captions", std::move(captions)}};
        if (entry.m_mirrorOf) {
            item["mirrorOf"] = *entry.m_mirrorOf;
        }
        if (entry.m_performer) {
            item["performer"] = *entry.m_performer;
        }
        if (entry.m_style) {
            item["style"] = *entry.m_style;
        }
        entries.push_back(std::move(item));
    }
    Json sources = Json::array();
    for (const ManifestSource& source : manifest.m_sources) {
        sources.push_back(Json{
            {"id", source.m_id},
            {"terms", sourceTermsName(source.m_terms)},
            {"licence", source.m_licence},
            {"attribution", source.m_attribution}});
    }
    Json takes = Json::array();
    for (const ManifestTake& take : manifest.m_takes) {
        Json lost = Json::array();
        for (const LostTime& time : take.m_lost) {
            lost.push_back(Json{{"reason", time.m_reason}, {"seconds", time.m_seconds}});
        }
        takes.push_back(Json{
            {"source", take.m_source},
            {"take", take.m_take},
            {"action", take.m_action},
            {"readSeconds", take.m_readSeconds},
            {"lost", std::move(lost)}});
    }
    return Json{
               {"formatVersion", DATASET_FORMAT_VERSION},
               {"frameSeconds", manifest.m_frameSeconds},
               {"featureLayout", WorldFeatureLayout::VERSION},
               {"featureWidth", manifest.m_featureWidth},
               {"bones", manifest.m_bones},
               {"sources", std::move(sources)},
               {"takes", std::move(takes)},
               {"segments", std::move(entries)}}
               .dump(2) +
           "\n";
}

ToolResult<DatasetManifest> parseManifestJson(std::string_view text) {
    const Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return invalidData<DatasetManifest>("the manifest is not a JSON object");
    }
    DatasetReader reader;
    DatasetManifest manifest;
    reader.version(root, "manifest");
    const Json* layout = reader.field(root, "featureLayout", "manifest", Json::value_t::number_unsigned);
    manifest.m_frameSeconds = reader.number(root, "frameSeconds", "manifest");
    const Json* width = reader.field(root, "featureWidth", "manifest", Json::value_t::number_unsigned);
    const Json* bones = reader.field(root, "bones", "manifest", Json::value_t::array);
    if (reader.failed()) {
        return invalidData<DatasetManifest>(reader.message());
    }
    if (layout->get<std::uint32_t>() != WorldFeatureLayout::VERSION) {
        return invalidData<DatasetManifest>(
            "manifest.featureLayout must be " + std::to_string(WorldFeatureLayout::VERSION));
    }
    manifest.m_featureWidth = width->get<std::uint32_t>();
    for (const Json& bone : *bones) {
        if (!bone.is_string()) {
            return invalidData<DatasetManifest>("manifest.bones must hold bone names");
        }
        manifest.m_bones.push_back(bone.get<std::string>());
    }
    readSources(reader, root, manifest.m_sources);
    readTakes(reader, root, manifest.m_takes);
    readEntries(reader, root, manifest.m_entries);
    if (reader.failed()) {
        return invalidData<DatasetManifest>(reader.message());
    }
    return ToolResult<DatasetManifest>::success(std::move(manifest));
}

std::vector<std::string> attachCaptions(DatasetManifest& manifest, const std::vector<SegmentCaptions>& captions) {
    std::map<std::string, const std::vector<Caption>*, std::less<>> byName;
    for (const SegmentCaptions& segment : captions) {
        byName[segment.m_segment] = &segment.m_captions;
    }
    std::vector<std::string> missing;
    for (ManifestEntry& entry : manifest.m_entries) {
        const std::string& own = entry.m_mirrorOf.value_or(entry.m_segment);
        const auto found = byName.find(own);
        if (found == byName.end() || found->second->empty()) {
            entry.m_captions.clear();
            missing.push_back(entry.m_segment);
            continue;
        }
        entry.m_captions = *found->second;
        if (entry.m_mirrorOf) {
            for (Caption& caption : entry.m_captions) {
                caption.m_text = mirrorCaption(caption.m_text);
                if (caption.m_rewrites) {
                    caption.m_rewrites = mirrorCaption(*caption.m_rewrites);
                }
            }
        }
    }
    return missing;
}

std::vector<std::string> manifestProblems(const DatasetManifest& manifest) {
    std::vector<std::string> problems;
    for (const ManifestSource& source : manifest.m_sources) {
        if (source.m_terms == SourceTerms::DEMO) {
            problems.push_back("source " + source.m_id + " is for demonstrations only");
        }
    }
    std::map<std::string, DatasetSplit, std::less<>> splits;
    std::map<std::string, bool, std::less<>> mirrored;
    for (const ManifestEntry& entry : manifest.m_entries) {
        if (entry.m_provenance.m_licence.empty()) {
            problems.push_back(entry.m_segment + " has no licence");
        }
        const std::string& source = entry.m_provenance.m_source;
        if (std::ranges::find(manifest.m_sources, source, &ManifestSource::m_id) == manifest.m_sources.end()) {
            problems.push_back(entry.m_segment + " comes from " + source + ", which the manifest does not list");
        }
        std::ranges::move(
            captionProblems(SegmentCaptions{entry.m_segment, entry.m_captions}), std::back_inserter(problems));
        const auto oneSet = [&](const std::string& whole) {
            const auto [split, added] = splits.emplace(whole, entry.m_split);
            if (!added && split->second != entry.m_split) {
                problems.push_back(entry.m_segment + " is in another set than the rest of " + whole);
            }
        };
        oneSet("take " + source + "/" + entry.m_provenance.m_take);
        if (entry.m_performer) {
            oneSet("performer " + source + "/" + *entry.m_performer);
        }
        if (entry.m_mirrorOf) {
            mirrored[*entry.m_mirrorOf] = true;
        } else {
            mirrored.try_emplace(entry.m_segment, false);
        }
    }
    for (const auto& [segment, hasMirror] : mirrored) {
        if (!hasMirror) {
            problems.push_back(segment + " has no mirror image");
        }
    }
    return problems;
}

std::vector<std::string> hoursAudit(const DatasetManifest& manifest) {
    struct Account {
        std::size_t m_takes = 0;
        double m_read = 0.0;
        double m_kept = 0.0;
        TimeByName m_lost;
        TimeByName m_actions;
    };
    std::map<std::string, Account, std::less<>> accounts;
    for (const ManifestTake& take : manifest.m_takes) {
        Account& account = accounts[take.m_source];
        double kept = take.m_readSeconds;
        for (const LostTime& lost : take.m_lost) {
            account.m_lost[lost.m_reason] += lost.m_seconds;
            kept -= lost.m_seconds;
        }
        ++account.m_takes;
        account.m_read += take.m_readSeconds;
        account.m_kept += kept;
        account.m_actions[take.m_action] += kept;
    }
    std::vector<std::string> lines;
    for (const auto& [source, account] : accounts) {
        lines.push_back(
            source + ": " + std::to_string(account.m_takes) + " takes, " + hours(account.m_read) + " read, " +
            hours(account.m_kept) + " kept");
        for (const auto& [reason, seconds] : account.m_lost) {
            lines.push_back(source + " lost to " + reason + ": " + hours(seconds));
        }
        for (const auto& [action, seconds] : account.m_actions) {
            lines.push_back(source + " kept of " + action + ": " + hours(seconds));
        }
    }
    return lines;
}

}  // namespace MakersDozen::Tools::Motion
