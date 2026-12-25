#pragma once

#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

namespace MakersDozen::Export {

/// Writes JSON from front to back. Every value inside of an object follows its `key`.
class JsonText final {
public:
    JsonText& beginObject();
    JsonText& endObject();
    JsonText& beginArray();
    JsonText& endArray();
    JsonText& key(std::string_view name);

    JsonText& value(std::string_view text);
    JsonText& value(const char* text);
    JsonText& value(double number);
    JsonText& value(std::uint64_t number);
    JsonText& value(bool isSo);
    /// An array of numbers, none of which may be infinite or not a number.
    JsonText& numbers(std::span<const float> numbers);
    JsonText& numbers(std::initializer_list<float> numbers);

    [[nodiscard]] const std::string& text() const noexcept;

private:
    void separate();

    std::string m_text;
    bool m_isFirst = true;
};

}  // namespace MakersDozen::Export
