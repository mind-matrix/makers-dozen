#include "MakersDozen/Tools/Motion/MotionSource.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Json = nlohmann::json;

constexpr double AXIS_TOLERANCE = 1e-9;
constexpr std::string_view UNNAMED_ACTION = "unnamed";

ToolResult<MotionSource> invalid(std::string field, std::string_view reason) {
    return Common::toolFailure<MotionSource>(
        ToolErrorCode::INVALID_ARGUMENT, std::move(field) + ": " + std::string(reason));
}

[[nodiscard]] bool
onlyKnownFields(const Json& object, std::initializer_list<std::string_view> allowed, std::string& unknown) {
    for (const auto& [key, value] : object.items()) {
        if (std::ranges::find(allowed, std::string_view(key)) == allowed.end()) {
            unknown = key;
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool readText(const Json& object, std::string_view key, bool required, std::string& target) {
    const auto found = object.find(key);
    if (found == object.end()) {
        return !required;
    }
    if (!found->is_string() || found->get<std::string>().empty()) {
        return false;
    }
    target = found->get<std::string>();
    return true;
}

/// Reads the stretches of each take, or names the field that is wrong.
[[nodiscard]] std::optional<std::string> readCuts(
    const Json& document,
    std::map<std::string, std::vector<FrameRange>, std::less<>>& cuts) {
    const auto found = document.find("cuts");
    if (found == document.end()) {
        return std::nullopt;
    }
    if (!found->is_object()) {
        return "cuts";
    }
    for (const auto& [take, stretches] : found->items()) {
        if (!stretches.is_array() || stretches.empty()) {
            return "cuts." + take;
        }
        for (const Json& stretch : stretches) {
            if (!stretch.is_array() || stretch.size() != 2 || !stretch[0].is_number_unsigned() ||
                !stretch[1].is_number_unsigned() || stretch[0].get<std::size_t>() > stretch[1].get<std::size_t>()) {
                return "cuts." + take;
            }
            cuts[take].push_back(FrameRange{stretch[0].get<std::size_t>(), stretch[1].get<std::size_t>()});
        }
    }
    return std::nullopt;
}

/// Reads the list `key` of objects that give `takes` and the text `about` them.
[[nodiscard]] bool
readNotes(const Json& document, std::string_view key, std::string_view about, std::vector<TakeNote>& notes) {
    const auto found = document.find(key);
    if (found == document.end()) {
        return true;
    }
    if (!found->is_array()) {
        return false;
    }
    for (const Json& item : *found) {
        TakeNote note;
        std::string unknown;
        if (!item.is_object() || !onlyKnownFields(item, {"takes", about}, unknown) ||
            !readText(item, "takes", true, note.m_takes) || !readText(item, about, true, note.m_text)) {
            return false;
        }
        notes.push_back(std::move(note));
    }
    return true;
}

/// Whether `text` matches `pattern`, in which `*` stands for any run of characters.
[[nodiscard]] bool matches(std::string_view pattern, std::string_view text) {
    const std::size_t star = pattern.find('*');
    if (star == std::string_view::npos) {
        return pattern == text;
    }
    if (!text.starts_with(pattern.substr(0, star))) {
        return false;
    }
    const std::string_view rest = pattern.substr(star + 1);
    for (std::size_t from = star; from <= text.size(); ++from) {
        if (matches(rest, text.substr(from))) {
            return true;
        }
    }
    return false;
}

[[nodiscard]] std::optional<std::string> firstNote(const std::vector<TakeNote>& notes, std::string_view take) {
    const auto found = std::ranges::find_if(notes, [&](const TakeNote& note) { return matches(note.m_takes, take); });
    return found == notes.end() ? std::nullopt : std::optional<std::string>(found->m_text);
}

/// What of `take` comes before `end`, all of it when it does not hold `end`; nothing without an `end`.
[[nodiscard]] std::optional<std::string> nameUpTo(const std::optional<std::string>& end, std::string_view take) {
    return end ? std::optional<std::string>(take.substr(0, take.find(*end))) : std::nullopt;
}

struct NamedTerms {
    SourceTerms m_terms;
    std::string_view m_name;
};
constexpr std::array<NamedTerms, 3> TERMS = {{
    {SourceTerms::RELEASE, "release"},
    {SourceTerms::PENDING, "pending"},
    {SourceTerms::DEMO, "demo"},
}};

}  // namespace

std::string_view sourceTermsName(SourceTerms terms) noexcept {
    return std::ranges::find(TERMS, terms, &NamedTerms::m_terms)->m_name;
}

std::optional<SourceTerms> parseSourceTerms(std::string_view name) noexcept {
    const auto found = std::ranges::find(TERMS, name, &NamedTerms::m_name);
    return found == TERMS.end() ? std::nullopt : std::optional<SourceTerms>(found->m_terms);
}

std::string takeName(const MotionSource& source, const std::filesystem::path& path) {
    std::string name = path.stem().string();
    std::filesystem::path folder = path.parent_path();
    for (std::uint32_t count = 0; count < source.m_nameFolders && folder.has_filename(); ++count) {
        name = folder.filename().string() + "_" + name;
        folder = folder.parent_path();
    }
    return name;
}

std::optional<std::string> exclusionReason(const MotionSource& source, std::string_view take) {
    return firstNote(source.m_excluded, take);
}

bool isLoop(const MotionSource& source, std::string_view take) {
    return std::ranges::any_of(source.m_loops, [&](const std::string& takes) { return matches(takes, take); });
}

std::string takeAction(const MotionSource& source, std::string_view take) {
    return firstNote(source.m_actions, take).value_or(std::string(UNNAMED_ACTION));
}

std::optional<std::string> takePerformer(const MotionSource& source, std::string_view take) {
    return nameUpTo(source.m_performerEnds, take);
}

std::optional<std::string> takeStyle(const MotionSource& source, std::string_view take) {
    return nameUpTo(source.m_styleEnds, take);
}

std::optional<Vec3d> parseSignedAxis(std::string_view text) noexcept {
    if (text.size() != 2 || (text[0] != '+' && text[0] != '-')) {
        return std::nullopt;
    }
    const double sign = text[0] == '+' ? 1.0 : -1.0;
    switch (text[1]) {
        case 'x':
            return Vec3d{sign, 0.0, 0.0};
        case 'y':
            return Vec3d{0.0, sign, 0.0};
        case 'z':
            return Vec3d{0.0, 0.0, sign};
        default:
            return std::nullopt;
    }
}

ToolResult<MotionSource> parseMotionSource(std::string_view text) {
    const Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return invalid("source", "is not a JSON object");
    }
    std::string unknown;
    if (!onlyKnownFields(
            document,
            {"formatVersion", "id",           "name",          "licence",  "attribution", "url",
             "format",        "frameSeconds", "metresPerUnit", "up",       "forward",     "bones",
             "terms",         "cuts",         "exclude",       "actions",  "loops",       "calibrated",
             "restTake",      "nameFolders",  "performerEnds", "styleEnds"},
            unknown)) {
        return invalid(unknown, "is not a known field");
    }
    const auto version = document.find("formatVersion");
    if (version == document.end() || !version->is_number_unsigned() ||
        version->get<std::uint32_t>() != MOTION_SOURCE_FORMAT_VERSION) {
        return invalid("formatVersion", "must be 2");
    }
    MotionSource source;
    if (!readText(document, "id", true, source.m_id) || !std::ranges::all_of(source.m_id, [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_';
        })) {
        return invalid("id", "must be letters, digits, '-' and '_'");
    }
    if (!readText(document, "licence", true, source.m_licence)) {
        return invalid("licence", "must be a non-empty string");
    }
    if (!readText(document, "name", false, source.m_name) ||
        !readText(document, "attribution", false, source.m_attribution) ||
        !readText(document, "url", false, source.m_url)) {
        return invalid("name, attribution or url", "must be a non-empty string when given");
    }
    std::string terms;
    if (!readText(document, "terms", true, terms) || !parseSourceTerms(terms)) {
        return invalid("terms", "must be 'release', 'pending' or 'demo'");
    }
    source.m_terms = *parseSourceTerms(terms);
    std::string format;
    if (!readText(document, "format", true, format) || (format != "bvh" && format != "asf-amc" && format != "fbx")) {
        return invalid("format", "must be 'bvh', 'asf-amc' or 'fbx'");
    }
    source.m_format = format == "bvh" ? TakeFormat::BVH : format == "fbx" ? TakeFormat::FBX : TakeFormat::ASF_AMC;
    if (const auto frameSeconds = document.find("frameSeconds"); frameSeconds != document.end()) {
        if (!frameSeconds->is_number() || frameSeconds->get<double>() <= 0.0) {
            return invalid("frameSeconds", "must be a positive number");
        }
        source.m_frameSeconds = frameSeconds->get<double>();
    } else if (source.m_format == TakeFormat::ASF_AMC) {
        return invalid("frameSeconds", "is required for 'asf-amc', whose files do not store it");
    }
    const auto scale = document.find("metresPerUnit");
    if (scale == document.end() || !scale->is_number() || scale->get<double>() <= 0.0) {
        return invalid("metresPerUnit", "must be a positive number");
    }
    source.m_metresPerUnit = scale->get<double>();
    std::string upText;
    std::string forwardText;
    if (!readText(document, "up", true, upText) || !readText(document, "forward", true, forwardText)) {
        return invalid("up and forward", "must be axes written like '+y' or '-z'");
    }
    const Vec3d up = parseSignedAxis(upText).value_or(Vec3d{});
    const Vec3d forward = parseSignedAxis(forwardText).value_or(Vec3d{});
    if (Common::length(up) == 0.0 || Common::length(forward) == 0.0 ||
        std::abs(Common::dot(up, forward)) > AXIS_TOLERANCE) {
        return invalid("up and forward", "must be two different axes, each written like '+y' or '-z'");
    }
    const Common::Mat3d sourceAxes = Common::fromColumns(up, forward, Common::cross(up, forward));
    const Common::Mat3d gltfAxes = Common::fromColumns({0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}, {1.0, 0.0, 0.0});
    source.m_toGltf = gltfAxes * Common::transpose(sourceAxes);

    const auto bones = document.find("bones");
    if (bones == document.end() || !bones->is_object() || bones->empty()) {
        return invalid("bones", "must be an object mapping canonical bones to source joints");
    }
    std::set<std::string> targets;
    for (const auto& [target, value] : bones->items()) {
        BoneMapEntry entry;
        entry.m_target = target;
        const std::string field = "bones." + target;
        if (value.is_string() && !value.get<std::string>().empty()) {
            entry.m_source = value.get<std::string>();
        } else if (value.is_object()) {
            if (!onlyKnownFields(value, {"source", "aim", "rest"}, unknown)) {
                return invalid(field + "." + unknown, "is not a known field");
            }
            std::string aim;
            if (!readText(value, "source", true, entry.m_source) || !readText(value, "aim", false, aim)) {
                return invalid(field, "must have a non-empty 'source' and, when given, a non-empty 'aim'");
            }
            if (!aim.empty()) {
                entry.m_aim = aim;
            }
            std::string rest = "aim";
            if (!readText(value, "rest", false, rest) || (rest != "aim" && rest != "level" && rest != "same")) {
                return invalid(field + ".rest", "must be 'aim', 'level' or 'same'");
            }
            entry.m_rest = rest == "aim" ? RestMatch::AIM : rest == "level" ? RestMatch::LEVEL : RestMatch::SAME;
        } else {
            return invalid(field, "must be a source joint name or an object with 'source'");
        }
        source.m_bones.push_back(std::move(entry));
    }
    if (std::optional<std::string> problem = readCuts(document, source.m_cuts)) {
        return invalid(*problem, "must map a take to its stretches, each [first, last] with first not after last");
    }
    if (!readNotes(document, "exclude", "reason", source.m_excluded)) {
        return invalid("exclude", "must list objects with 'takes' and 'reason'");
    }
    if (!readNotes(document, "actions", "action", source.m_actions)) {
        return invalid("actions", "must list objects with 'takes' and 'action'");
    }
    if (const auto loops = document.find("loops"); loops != document.end()) {
        if (!loops->is_array() || !std::ranges::all_of(*loops, [](const Json& takes) { return takes.is_string(); })) {
            return invalid("loops", "must list names of takes");
        }
        source.m_loops = loops->get<std::vector<std::string>>();
    }
    if (const auto calibrated = document.find("calibrated"); calibrated != document.end()) {
        if (!calibrated->is_boolean()) {
            return invalid("calibrated", "must be true or false");
        }
        source.m_calibrated = calibrated->get<bool>();
    }
    std::string restTake;
    if (!readText(document, "restTake", false, restTake) || (!restTake.empty() && source.m_format != TakeFormat::FBX)) {
        return invalid("restTake", "must be the name of a take of an 'fbx' source");
    }
    if (!restTake.empty()) {
        source.m_restTake = std::move(restTake);
    }
    if (const auto folders = document.find("nameFolders"); folders != document.end()) {
        if (!folders->is_number_unsigned()) {
            return invalid("nameFolders", "must be a whole number that is not negative");
        }
        source.m_nameFolders = folders->get<std::uint32_t>();
    }
    for (const auto& [key, end] :
         {std::pair{"performerEnds", &source.m_performerEnds}, std::pair{"styleEnds", &source.m_styleEnds}}) {
        std::string value;
        if (!readText(document, key, false, value)) {
            return invalid(key, "must be a non-empty string when given");
        }
        if (!value.empty()) {
            *end = std::move(value);
        }
    }
    return ToolResult<MotionSource>::success(std::move(source));
}

}  // namespace MakersDozen::Tools::Motion
