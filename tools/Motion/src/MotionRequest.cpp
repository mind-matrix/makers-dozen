#include "MakersDozen/Tools/Motion/MotionRequest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Common/Sha256.h"
#include "MakersDozen/Tools/Motion/HandPoses.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Json = nlohmann::json;

constexpr std::uint32_t MOST_TAKES = 16;
constexpr double STRONGEST_GUIDANCE = 10.0;
/// The shortest stretch that can be made anew, in seconds.
constexpr double SHORTEST_EDIT_SECONDS = 0.3;
constexpr double LARGEST = std::numeric_limits<double>::max();

constexpr std::array<std::pair<std::string_view, Limb>, 4> LIMB_NAMES = {
    {{"left hand", Limb::LEFT_HAND},
     {"right hand", Limb::RIGHT_HAND},
     {"left foot", Limb::LEFT_FOOT},
     {"right foot", Limb::RIGHT_FOOT}}};

[[nodiscard]] std::string withDigit(double value) {
    const std::string text = std::to_string(std::round(value * 10.0) / 10.0);
    return text.substr(0, text.find('.') + 2);
}

[[nodiscard]] std::string itemName(std::string_view list, std::size_t index) {
    return std::string(list) + "[" + std::to_string(index) + "]";
}

/// Reads the fields of one object of a request and keeps the first thing that is wrong with them.
class Fields final {
public:
    /// The fields of `object`, whose own name is `name`; the whole request has none.
    Fields(const Json& object, std::string name, std::string& problem) :
            m_object(object), m_name(std::move(name)), m_problem(problem) {
        if (!object.is_object()) {
            report("", "is not an object");
        }
    }

    [[nodiscard]] bool has(const char* field) {
        m_known.insert(field);
        return m_object.is_object() && m_object.contains(field) && !m_object.at(field).is_null();
    }

    /// The value of `field`, with an empty one when it is missing.
    [[nodiscard]] const Json& at(const char* field) {
        static const Json NOTHING;
        return has(field) ? m_object.at(field) : NOTHING;
    }

    [[nodiscard]] std::string text(const char* field) {
        const Json& value = at(field);
        if (!value.is_string() || value.get_ref<const std::string&>().empty()) {
            report(field, "has to be a text that is not empty");
            return {};
        }
        return value.get<std::string>();
    }

    [[nodiscard]] double number(const char* field, double least = -LARGEST, double most = LARGEST) {
        const Json& value = at(field);
        const double number = value.is_number() ? value.get<double>() : std::numeric_limits<double>::quiet_NaN();
        if (!(number >= least && number <= most)) {
            report(
                field,
                least == -LARGEST ? "has to be a number"
                                  : "has to be a number from " + withDigit(least) +
                                        (most == LARGEST ? " on" : " to " + withDigit(most)));
            return least == -LARGEST ? 0.0 : least;
        }
        return number;
    }

    [[nodiscard]] std::uint64_t count(const char* field, std::uint64_t least, std::uint64_t most) {
        const Json& value = at(field);
        if (!value.is_number_unsigned() || value.get<std::uint64_t>() < least || value.get<std::uint64_t>() > most) {
            report(
                field,
                "has to be a whole number from " + std::to_string(least) +
                    (most == std::numeric_limits<std::uint64_t>::max() ? " on" : " to " + std::to_string(most)));
            return least;
        }
        return value.get<std::uint64_t>();
    }

    [[nodiscard]] bool flag(const char* field) {
        const Json& value = at(field);
        if (!value.is_boolean()) {
            report(field, "has to be true or false");
            return false;
        }
        return value.get<bool>();
    }

    /// The objects in the list `field`, each handed to `read` as `Fields`.
    template <typename Read>
    void list(const char* field, const Read& read) {
        if (!has(field)) {
            return;
        }
        const Json& value = at(field);
        if (!value.is_array()) {
            report(field, "has to be a list");
            return;
        }
        for (std::size_t index = 0; index < value.size(); ++index) {
            Fields item(value[index], itemName(field, index), m_problem);
            read(item);
            item.finish();
        }
    }

    /// Reports the first field that nothing asked for.
    void finish() {
        if (!m_object.is_object()) {
            return;
        }
        for (const auto& [field, value] : m_object.items()) {
            if (!m_known.contains(field)) {
                report(field, "is not a field this program knows");
            }
        }
    }

    /// Where the first problem is kept, for the fields of an object inside this one.
    [[nodiscard]] std::string& problem() noexcept {
        return m_problem;
    }

    void report(const std::string& field, const std::string& reason) {
        if (m_problem.empty()) {
            m_problem = m_name + (m_name.empty() || field.empty() ? "" : ".") + field + ": " + reason;
        }
    }

private:
    const Json& m_object;
    std::string m_name;
    std::string& m_problem;
    std::set<std::string, std::less<>> m_known;
};

[[nodiscard]] RequestedPose readPose(Fields& fields) {
    RequestedPose pose{.m_clip = fields.text("clip")};
    if (const Json& frame = fields.at("frame"); frame != "last") {
        pose.m_frame = fields.count("frame", 0, std::numeric_limits<std::uint32_t>::max());
    }
    if (const Json& at = fields.at("at"); at != "end") {
        pose.m_at = fields.number("at", 0.0, LONGEST_CLIP_SECONDS);
    }
    if (fields.has("x") || fields.has("z")) {
        pose.m_place = std::pair{fields.number("x"), fields.number("z")};
    }
    if (fields.has("heading")) {
        pose.m_heading = fields.number("heading");
    }
    return pose;
}

[[nodiscard]] RequestedPoint readPoint(Fields& fields) {
    RequestedPoint point{
        .m_at = fields.number("at", 0.0, LONGEST_CLIP_SECONDS), .m_x = fields.number("x"), .m_z = fields.number("z")};
    if (fields.has("heading")) {
        point.m_heading = fields.number("heading");
    }
    return point;
}

[[nodiscard]] RequestedReach readReach(Fields& fields) {
    const std::string name = fields.text("limb");
    const auto limb = std::ranges::find(LIMB_NAMES, name, [](const auto& entry) { return entry.first; });
    if (limb == LIMB_NAMES.end()) {
        fields.report("limb", "has to be left hand, right hand, left foot or right foot");
    }
    return {
        .m_limb = limb == LIMB_NAMES.end() ? Limb::RIGHT_HAND : limb->second,
        .m_at = fields.number("at", 0.0, LONGEST_CLIP_SECONDS),
        .m_place = {fields.number("x"), fields.number("y"), fields.number("z")}};
}

[[nodiscard]] MotionRequest readRequest(Fields& fields) {
    if (fields.at("formatVersion") != MOTION_REQUEST_FORMAT_VERSION) {
        fields.report("formatVersion", "has to be " + std::to_string(MOTION_REQUEST_FORMAT_VERSION));
    }
    (void)fields.has("$schema");
    MotionRequest request{.m_name = fields.text("name"), .m_prompt = fields.text("prompt")};
    if (fields.has("seconds")) {
        request.m_seconds = fields.number("seconds", SHORTEST_CLIP_SECONDS, LONGEST_CLIP_SECONDS);
    }
    if (fields.has("seed")) {
        request.m_seed = fields.count("seed", 0, std::numeric_limits<std::uint64_t>::max());
    }
    if (fields.has("takes")) {
        request.m_takes = static_cast<std::uint32_t>(fields.count("takes", 1, MOST_TAKES));
    }
    request.m_loops = fields.has("loop") && fields.flag("loop");
    const auto optionalText = [&](const char* field, std::optional<std::string>& value) {
        if (fields.has(field)) {
            value = fields.text(field);
        }
    };
    optionalText("style", request.m_style);
    optionalText("hands", request.m_hands);
    optionalText("model", request.m_model);
    if (fields.has("textGuidance")) {
        request.m_textGuidance = fields.number("textGuidance", 0.0, STRONGEST_GUIDANCE);
    }
    if (fields.has("targetGuidance")) {
        request.m_targetGuidance = fields.number("targetGuidance", 0.0, STRONGEST_GUIDANCE);
    }
    fields.list("poses", [&](Fields& item) { request.m_poses.push_back(readPose(item)); });
    fields.list("path", [&](Fields& item) { request.m_path.push_back(readPoint(item)); });
    fields.list("reaches", [&](Fields& item) { request.m_reaches.push_back(readReach(item)); });
    if (fields.has("edit")) {
        Fields edit(fields.at("edit"), "edit", fields.problem());
        request.m_edit = RequestedEdit{
            .m_clip = edit.text("clip"),
            .m_from = edit.number("from", 0.0, LONGEST_CLIP_SECONDS),
            .m_to = edit.number("to", 0.0, LONGEST_CLIP_SECONDS)};
        edit.finish();
    }
    fields.finish();
    return request;
}

[[nodiscard]] std::size_t frameOf(double seconds) {
    return static_cast<std::size_t>(std::llround(seconds / DATASET_FRAME_SECONDS));
}

[[nodiscard]] std::string timeProblem(const MotionRequest& request) {
    if (request.m_seconds) {
        const auto isAfter = [&](double at) { return frameOf(at) > frameOf(*request.m_seconds); };
        const auto problem = [&](const std::string& item, double at) {
            return item + ".at: " + withDigit(at) + " s is after the end of the clip at " +
                   withDigit(*request.m_seconds) + " s";
        };
        for (std::size_t index = 0; index < request.m_poses.size(); ++index) {
            if (request.m_poses[index].m_at && isAfter(*request.m_poses[index].m_at)) {
                return problem(itemName("poses", index), *request.m_poses[index].m_at);
            }
        }
        for (std::size_t index = 0; index < request.m_path.size(); ++index) {
            if (isAfter(request.m_path[index].m_at)) {
                return problem(itemName("path", index), request.m_path[index].m_at);
            }
        }
        for (std::size_t index = 0; index < request.m_reaches.size(); ++index) {
            if (isAfter(request.m_reaches[index].m_at)) {
                return problem(itemName("reaches", index), request.m_reaches[index].m_at);
            }
        }
    }
    std::vector<std::optional<std::size_t>> frames;
    for (std::size_t index = 0; index < request.m_poses.size(); ++index) {
        const std::optional<double>& at = request.m_poses[index].m_at ? request.m_poses[index].m_at : request.m_seconds;
        const std::optional<std::size_t> frame = at ? std::optional(frameOf(*at)) : std::nullopt;
        if (std::ranges::find(frames, frame) != frames.end()) {
            return itemName("poses", index) + ".at: another pose is at the same frame";
        }
        frames.push_back(frame);
    }
    return {};
}

[[nodiscard]] std::string pathProblem(const MotionRequest& request) {
    struct Place {
        double m_at = 0.0;
        double m_x = 0.0;
        double m_z = 0.0;
        std::string m_name;
    };
    std::vector<Place> places{{0.0, 0.0, 0.0, ""}};
    for (std::size_t index = 0; index < request.m_path.size(); ++index) {
        const RequestedPoint& point = request.m_path[index];
        if (index > 0 && frameOf(point.m_at) <= frameOf(request.m_path[index - 1].m_at)) {
            return itemName("path", index) + ".at: has to be later than the point before";
        }
        places.push_back({point.m_at, point.m_x, point.m_z, itemName("path", index)});
    }
    for (std::size_t index = 0; index < request.m_poses.size(); ++index) {
        const RequestedPose& pose = request.m_poses[index];
        const std::optional<double>& at = pose.m_at ? pose.m_at : request.m_seconds;
        if (pose.m_place && at) {
            places.push_back({*at, pose.m_place->first, pose.m_place->second, itemName("poses", index)});
        }
    }
    std::ranges::stable_sort(places, {}, &Place::m_at);
    if (places.size() > 1 && places[1].m_at == 0.0) {
        places.erase(places.begin());
    }
    for (std::size_t index = 1; index < places.size(); ++index) {
        const Place& from = places[index - 1];
        const Place& to = places[index];
        const double distance = std::hypot(to.m_x - from.m_x, to.m_z - from.m_z);
        const double seconds = std::max(to.m_at - from.m_at, DATASET_FRAME_SECONDS);
        if (distance / seconds > FASTEST_PATH) {
            return to.m_name + ": " + withDigit(distance / seconds) + " m/s from the place before is faster than " +
                   withDigit(FASTEST_PATH) + " m/s";
        }
    }
    return {};
}

[[nodiscard]] std::string combinationProblem(const MotionRequest& request) {
    const bool hasTargets = !request.m_poses.empty() || !request.m_path.empty() || !request.m_reaches.empty();
    if (request.m_loops) {
        if (hasTargets) {
            return "loop: a loop cannot have poses, a path or reaches";
        }
        if (request.m_seconds && *request.m_seconds < SHORTEST_LOOP_SECONDS) {
            return "seconds: a loop has to last at least " + withDigit(SHORTEST_LOOP_SECONDS) + " s";
        }
    }
    if (request.m_edit) {
        if (hasTargets || request.m_loops || request.m_seconds) {
            return "edit: cannot be combined with seconds, loop, poses, path or reaches";
        }
        const double seconds = request.m_edit->m_to - request.m_edit->m_from;
        if (seconds < SHORTEST_EDIT_SECONDS || seconds > LONGEST_EDIT_SECONDS) {
            return "edit.to: the stretch has to last " + withDigit(SHORTEST_EDIT_SECONDS) + " to " +
                   withDigit(LONGEST_EDIT_SECONDS) + " s";
        }
    }
    return {};
}

[[nodiscard]] Json toJson(const MotionRequest& request) {
    Json json{
        {"formatVersion", MOTION_REQUEST_FORMAT_VERSION},
        {"name", request.m_name},
        {"prompt", request.m_prompt},
        {"seed", request.m_seed},
        {"takes", request.m_takes},
        {"loop", request.m_loops},
        {"poses", Json::array()},
        {"path", Json::array()},
        {"reaches", Json::array()}};
    const auto add = [](Json& object, const char* field, const auto& value) {
        if (value) {
            object[field] = *value;
        }
    };
    add(json, "seconds", request.m_seconds);
    add(json, "style", request.m_style);
    add(json, "textGuidance", request.m_textGuidance);
    add(json, "targetGuidance", request.m_targetGuidance);
    add(json, "hands", request.m_hands);
    add(json, "model", request.m_model);
    for (const RequestedPose& pose : request.m_poses) {
        Json item{{"clip", pose.m_clip}, {"heading", pose.m_heading}, {"frame", "last"}, {"at", "end"}};
        add(item, "frame", pose.m_frame);
        add(item, "at", pose.m_at);
        if (pose.m_place) {
            item["x"] = pose.m_place->first;
            item["z"] = pose.m_place->second;
        }
        json["poses"].push_back(std::move(item));
    }
    for (const RequestedPoint& point : request.m_path) {
        Json item{{"at", point.m_at}, {"x", point.m_x}, {"z", point.m_z}};
        add(item, "heading", point.m_heading);
        json["path"].push_back(std::move(item));
    }
    for (const RequestedReach& reach : request.m_reaches) {
        const auto name = std::ranges::find(LIMB_NAMES, reach.m_limb, [](const auto& entry) { return entry.second; });
        json["reaches"].push_back(
            {{"limb", name->first},
             {"at", reach.m_at},
             {"x", reach.m_place.x},
             {"y", reach.m_place.y},
             {"z", reach.m_place.z}});
    }
    if (request.m_edit) {
        json["edit"] = {
            {"clip", request.m_edit->m_clip}, {"from", request.m_edit->m_from}, {"to", request.m_edit->m_to}};
    }
    return json;
}

}  // namespace

ToolResult<MotionRequest> parseMotionRequest(std::string_view text) {
    const Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded()) {
        return Common::toolFailure<MotionRequest>(ToolErrorCode::INVALID_DATA, "the request is not JSON");
    }
    std::string problem;
    Fields fields(document, "", problem);
    MotionRequest request = readRequest(fields);
    if (!problem.empty()) {
        return Common::toolFailure<MotionRequest>(ToolErrorCode::INVALID_DATA, std::move(problem));
    }
    if (const ToolResult<void> checked = checkMotionRequest(request); !checked) {
        return ToolResult<MotionRequest>::failure(checked.error());
    }
    return ToolResult<MotionRequest>::success(std::move(request));
}

ToolResult<void> checkMotionRequest(const MotionRequest& request) {
    std::string problem;
    if (request.m_prompt.find_first_not_of(" \t\r\n") == std::string::npos) {
        problem = "prompt: has to say what the clip shows";
    }
    if (request.m_seconds &&
        !(*request.m_seconds >= SHORTEST_CLIP_SECONDS && *request.m_seconds <= LONGEST_CLIP_SECONDS)) {
        problem =
            "seconds: has to be from " + withDigit(SHORTEST_CLIP_SECONDS) + " to " + withDigit(LONGEST_CLIP_SECONDS);
    }
    if (request.m_takes < 1 || request.m_takes > MOST_TAKES) {
        problem = "takes: has to be from 1 to " + std::to_string(MOST_TAKES);
    }
    if (request.m_hands && !findHandPose(*request.m_hands)) {
        problem =
            "hands: there is no hand pose '" + *request.m_hands + "'; there are relaxed, open, loose fist and fist";
    }
    for (const auto& check : {combinationProblem, timeProblem, pathProblem}) {
        if (problem.empty()) {
            problem = check(request);
        }
    }
    return problem.empty() ? ToolResult<void>::success()
                           : Common::toolFailure<void>(ToolErrorCode::INVALID_DATA, std::move(problem));
}

ToolResult<std::string> hashMotionRequest(const MotionRequest& request, const std::filesystem::path& directory) {
    Json json = toJson(request);
    std::vector<std::string> clips;
    for (const RequestedPose& pose : request.m_poses) {
        clips.push_back(pose.m_clip);
    }
    if (request.m_edit) {
        clips.push_back(request.m_edit->m_clip);
    }
    json["clipHashes"] = Json::array();
    for (const std::string& clip : clips) {
        const ToolResult<std::string> hash = Common::sha256OfFile(directory / clip);
        if (!hash) {
            return hash;
        }
        json["clipHashes"].push_back(hash.value());
    }
    return ToolResult<std::string>::success(Common::sha256(json.dump(-1, ' ', false, Json::error_handler_t::replace)));
}

ToolResult<bool> isRequestChanged(const std::filesystem::path& path) {
    using Result = ToolResult<bool>;
    const std::string name = path.string();
    const std::filesystem::path clipPath =
        name.substr(0, name.size() - MOTION_REQUEST_EXTENSION.size()) + std::string(CLIP_EXTENSION);
    if (!std::filesystem::exists(clipPath)) {
        return Result::success(false);
    }
    const ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return Result::failure(text.error());
    }
    const ToolResult<MotionRequest> request = parseMotionRequest(text.value());
    if (!request) {
        return Result::failure(request.error());
    }
    const ToolResult<std::string> hash = hashMotionRequest(request.value(), path.parent_path());
    if (!hash) {
        return Result::failure(hash.error());
    }
    const ToolResult<std::string> clipText = Common::readFileText(clipPath);
    if (!clipText) {
        return Result::failure(clipText.error());
    }
    const ToolResult<MotionClip> clip = parseClipJson(clipText.value());
    if (!clip) {
        return Result::failure(clip.error());
    }
    return Result::success(!clip.value().m_provenance.m_take.starts_with(hash.value() + ":"));
}

}  // namespace MakersDozen::Tools::Motion
