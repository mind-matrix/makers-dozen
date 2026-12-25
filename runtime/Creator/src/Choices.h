#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace MakersDozen::Creator {

/// The enumerator of `Choice` closest to `value`.
template <typename Choice>
[[nodiscard]] Choice choiceOf(double value) noexcept {
    const double last = static_cast<double>(Choice::COUNT) - 1.0;
    return static_cast<Choice>(std::clamp(std::round(value), 0.0, last));
}

/// The colour 0xRRGGBB closest to `value`.
[[nodiscard]] inline std::uint32_t colourOf(double value) noexcept {
    return static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, static_cast<double>(0xFFFFFF)));
}

/// The name of a value of one of several things that are alike, such as `Picture2Size`.
struct NumberedName {
    /// Which of them, from 0 on.
    std::size_t m_index = 0;
    /// What is left of the name after the number.
    std::string_view m_part{};
};

/// Splits `name`, which starts with `kind` and a number from 1 to `count`. Nothing for any other name.
[[nodiscard]] inline std::optional<NumberedName>
numberedName(std::string_view name, std::string_view kind, std::size_t count) noexcept {
    if (!name.starts_with(kind)) {
        return std::nullopt;
    }
    const std::string_view rest = name.substr(kind.size());
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), number);
    if (error != std::errc{} || number == 0 || number > count) {
        return std::nullopt;
    }
    return NumberedName{.m_index = number - 1, .m_part = rest.substr(static_cast<std::size_t>(end - rest.data()))};
}

}  // namespace MakersDozen::Creator
