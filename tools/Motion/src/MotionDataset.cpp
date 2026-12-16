#include "MakersDozen/Tools/Motion/MotionDataset.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <nlohmann/json.hpp>
#include <utility>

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

struct WordSwap {
    std::string_view m_from;
    std::string_view m_to;
};

constexpr std::array<WordSwap, 6> MIRROR_WORDS = {{
    {"left", "right"},
    {"Left", "Right"},
    {"LEFT", "RIGHT"},
    {"right", "left"},
    {"Right", "Left"},
    {"RIGHT", "LEFT"},
}};

bool isWordCharacter(char character) {
    return std::isalnum(static_cast<unsigned char>(character)) != 0 || character == '_';
}

std::string_view authorName(CaptionAuthor author) {
    return author == CaptionAuthor::PERSON ? "person" : "model";
}

Json captionJson(const Caption& caption) {
    return Json{
        {"text", caption.m_text},
        {"author", authorName(caption.m_author)},
        {"by", caption.m_by},
        {"reviewed", caption.m_reviewed}};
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
        if (author != "person" && author != "model") {
            fail(path + ".author", "must be person or model");
            return std::nullopt;
        }
        caption.m_author = author == "person" ? CaptionAuthor::PERSON : CaptionAuthor::MODEL;
        caption.m_reviewed = reviewed->get<bool>();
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
        if (version != nullptr && version->get<std::uint32_t>() != DATASET_FORMAT_VERSION) {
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
        std::size_t end = i;
        while (end < caption.size() && isWordCharacter(caption[end])) {
            ++end;
        }
        const std::string_view word = caption.substr(i, end - i);
        const auto swap = std::ranges::find(MIRROR_WORDS, word, &WordSwap::m_from);
        mirrored.append(swap == MIRROR_WORDS.end() ? word : swap->m_to);
        i = end;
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
    if (std::ranges::none_of(
            captions.m_captions, [](const Caption& caption) { return caption.m_author == CaptionAuthor::PERSON; })) {
        problems.push_back(name + " has no caption written by a person");
    }
    for (std::size_t i = 0; i < captions.m_captions.size(); ++i) {
        const Caption& caption = captions.m_captions[i];
        if (std::ranges::all_of(caption.m_text, [](char c) { return std::isspace(static_cast<unsigned char>(c)); })) {
            problems.push_back(name + " caption " + std::to_string(i + 1) + " is empty");
        }
        if (caption.m_author == CaptionAuthor::MODEL && !caption.m_reviewed) {
            problems.push_back(
                name + " caption " + std::to_string(i + 1) + " is a model's, and no person has reviewed it");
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
        entries.push_back(std::move(item));
    }
    return Json{
               {"formatVersion", DATASET_FORMAT_VERSION},
               {"frameSeconds", manifest.m_frameSeconds},
               {"featureWidth", manifest.m_featureWidth},
               {"bones", manifest.m_bones},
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
    const Json* frameSeconds = reader.field(root, "frameSeconds", "manifest", Json::value_t::number_float);
    const Json* width = reader.field(root, "featureWidth", "manifest", Json::value_t::number_unsigned);
    const Json* bones = reader.field(root, "bones", "manifest", Json::value_t::array);
    const Json* segments = reader.field(root, "segments", "manifest", Json::value_t::array);
    if (reader.failed()) {
        return invalidData<DatasetManifest>(reader.message());
    }
    manifest.m_frameSeconds = frameSeconds->get<double>();
    manifest.m_featureWidth = width->get<std::uint32_t>();
    for (const Json& bone : *bones) {
        if (!bone.is_string()) {
            return invalidData<DatasetManifest>("manifest.bones must hold bone names");
        }
        manifest.m_bones.push_back(bone.get<std::string>());
    }
    for (std::size_t i = 0; i < segments->size() && !reader.failed(); ++i) {
        const std::string path = "manifest.segments[" + std::to_string(i) + "]";
        const Json& item = (*segments)[i];
        if (!item.is_object()) {
            reader.fail(path, "must be an object");
            break;
        }
        ManifestEntry entry;
        entry.m_segment = reader.string(item, "segment", path);
        entry.m_clipFile = reader.string(item, "clip", path);
        entry.m_featureFile = reader.string(item, "features", path);
        entry.m_provenance.m_source = reader.string(item, "source", path);
        entry.m_provenance.m_take = reader.string(item, "take", path);
        entry.m_provenance.m_licence = reader.string(item, "licence", path);
        entry.m_provenance.m_attribution = reader.string(item, "attribution", path);
        const std::string split = reader.string(item, "split", path);
        const Json* frames = reader.field(item, "frames", path, Json::value_t::number_unsigned);
        const Json* captions = reader.field(item, "captions", path, Json::value_t::array);
        if (reader.failed()) {
            break;
        }
        const std::optional<DatasetSplit> parsedSplit = parseSplit(split);
        if (!parsedSplit) {
            reader.fail(path + ".split", "must be training, validation or test");
            break;
        }
        entry.m_split = *parsedSplit;
        entry.m_frames = frames->get<std::uint32_t>();
        entry.m_captions = reader.captions(*captions, path + ".captions");
        if (const auto mirror = item.find("mirrorOf"); mirror != item.end()) {
            if (!mirror->is_string()) {
                reader.fail(path + ".mirrorOf", "must be a segment name");
                break;
            }
            entry.m_mirrorOf = mirror->get<std::string>();
        }
        manifest.m_entries.push_back(std::move(entry));
    }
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
            }
        }
    }
    return missing;
}

std::vector<std::string> manifestProblems(const DatasetManifest& manifest) {
    std::vector<std::string> problems;
    std::map<std::string, DatasetSplit, std::less<>> takeSplits;
    std::map<std::string, bool, std::less<>> mirrored;
    for (const ManifestEntry& entry : manifest.m_entries) {
        if (entry.m_provenance.m_licence.empty()) {
            problems.push_back(entry.m_segment + " has no licence");
        }
        std::ranges::move(
            captionProblems(SegmentCaptions{entry.m_segment, entry.m_captions}), std::back_inserter(problems));
        const std::string take = entry.m_provenance.m_source + "/" + entry.m_provenance.m_take;
        const auto [split, added] = takeSplits.emplace(take, entry.m_split);
        if (!added && split->second != entry.m_split) {
            problems.push_back(entry.m_segment + " is in another set than the rest of take " + take);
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

}  // namespace MakersDozen::Tools::Motion
