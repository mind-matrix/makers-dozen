#include "CreatorOptions.h"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::string_view PACK_OPTION = "--pack";
constexpr std::string_view FONT_OPTION = "--font";
constexpr std::string_view FRAMES_OPTION = "--frames";
constexpr std::string_view SKIN_TINT_OPTION = "--skin-tint";
constexpr std::string_view OUTFIT_OPTION = "--outfit";
constexpr std::string_view HAIR_STYLE_OPTION = "--hair-style";
constexpr std::string_view CLIP_OPTION = "--clip";
constexpr std::string_view SHAPE_OPTION = "--shape";
constexpr std::string_view TURN_OPTION = "--turn";

template <typename T>
std::optional<T> parseNumber(std::string_view text) {
    T value{};
    const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

bool isDigit(char character) {
    return character >= '0' && character <= '9';
}

std::optional<float> parseDecimal(std::string_view text) {
    std::size_t position = 0;
    double sign = 1.0;
    if (position < text.size() && (text[position] == '-' || text[position] == '+')) {
        sign = text[position] == '-' ? -1.0 : 1.0;
        ++position;
    }
    double value = 0.0;
    std::size_t digits = 0;
    for (; position < text.size() && isDigit(text[position]); ++position, ++digits) {
        value = value * 10.0 + static_cast<double>(text[position] - '0');
    }
    if (position < text.size() && text[position] == '.') {
        ++position;
        double place = 0.1;
        for (; position < text.size() && isDigit(text[position]); ++position, ++digits, place *= 0.1) {
            value += place * static_cast<double>(text[position] - '0');
        }
    }
    if (digits == 0 || position != text.size() || !(value <= static_cast<double>(std::numeric_limits<float>::max()))) {
        return std::nullopt;
    }
    return static_cast<float>(sign * value);
}

bool parseShape(std::string_view text, CreatorOptions& options) {
    const std::size_t equals = text.find('=');
    if (equals == 0 || equals == std::string_view::npos) {
        return false;
    }
    const std::optional<float> value = parseDecimal(text.substr(equals + 1));
    if (!value.has_value() || !(*value >= 0.0f && *value <= 1.0f)) {
        return false;
    }
    options.m_shape.insert_or_assign(std::string(text.substr(0, equals)), *value);
    return true;
}

bool parseOption(std::string_view option, std::string_view value, CreatorOptions& options) {
    if (option == PACK_OPTION || option == FONT_OPTION || option == CLIP_OPTION) {
        if (value.empty()) {
            return false;
        }
        if (option == PACK_OPTION) {
            options.m_packPath = std::string(value);
        } else if (option == FONT_OPTION) {
            options.m_fontPath = std::string(value);
        } else {
            options.m_clip = std::string(value);
        }
        return true;
    }
    if (option == FRAMES_OPTION) {
        const std::optional<std::uint64_t> frames = parseNumber<std::uint64_t>(value);
        options.m_maxFrames = frames;
        return frames.has_value() && *frames > 0;
    }
    if (option == SKIN_TINT_OPTION || option == OUTFIT_OPTION || option == HAIR_STYLE_OPTION) {
        const std::optional<std::size_t> index = parseNumber<std::size_t>(value);
        (option == SKIN_TINT_OPTION ? options.m_skinTint
                                    : (option == OUTFIT_OPTION ? options.m_outfit : options.m_hairStyle)) = index;
        return index.has_value();
    }
    if (option == SHAPE_OPTION) {
        return parseShape(value, options);
    }
    if (option == TURN_OPTION) {
        const std::optional<float> radians = parseDecimal(value);
        options.m_turnRadians = radians.value_or(0.0f);
        return radians.has_value() && std::isfinite(*radians);
    }
    return false;
}

}  // namespace

std::optional<CreatorOptions> parseCreatorOptions(
    std::span<const std::string_view> arguments,
    std::string_view defaultPackPath) {
    CreatorOptions options;
    options.m_packPath = std::string(defaultPackPath);
    if (arguments.size() % 2 != 0) {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < arguments.size(); index += 2) {
        if (!parseOption(arguments[index], arguments[index + 1], options)) {
            return std::nullopt;
        }
    }
    return options;
}

}  // namespace MakersDozen::CharacterCreator
