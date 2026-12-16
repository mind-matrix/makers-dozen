#include "MakersDozen/Tools/Motion/MotionSource.h"

#include <algorithm>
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

}  // namespace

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
            {"formatVersion",
             "id",
             "name",
             "licence",
             "attribution",
             "url",
             "format",
             "frameSeconds",
             "metresPerUnit",
             "up",
             "forward",
             "bones"},
            unknown)) {
        return invalid(unknown, "is not a known field");
    }
    const auto version = document.find("formatVersion");
    if (version == document.end() || !version->is_number_unsigned() ||
        version->get<std::uint32_t>() != MOTION_SOURCE_FORMAT_VERSION) {
        return invalid("formatVersion", "must be 1");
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
    std::string format;
    if (!readText(document, "format", true, format) || (format != "bvh" && format != "asf-amc")) {
        return invalid("format", "must be 'bvh' or 'asf-amc'");
    }
    source.m_format = format == "bvh" ? TakeFormat::BVH : TakeFormat::ASF_AMC;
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
            if (!onlyKnownFields(value, {"source", "aim"}, unknown)) {
                return invalid(field + "." + unknown, "is not a known field");
            }
            std::string aim;
            if (!readText(value, "source", true, entry.m_source) || !readText(value, "aim", false, aim)) {
                return invalid(field, "must have a non-empty 'source' and, when given, a non-empty 'aim'");
            }
            if (!aim.empty()) {
                entry.m_aim = aim;
            }
        } else {
            return invalid(field, "must be a source joint name or an object with 'source'");
        }
        source.m_bones.push_back(std::move(entry));
    }
    return ToolResult<MotionSource>::success(std::move(source));
}

}  // namespace MakersDozen::Tools::Motion
