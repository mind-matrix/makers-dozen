#include "JsonText.h"

#include <array>
#include <charconv>

namespace MakersDozen::Export {

namespace {

constexpr std::string_view HEX = "0123456789abcdef";

template <typename Number>
void append(std::string& text, Number number) {
    std::array<char, 32> digits{};
    const std::to_chars_result end = std::to_chars(digits.data(), digits.data() + digits.size(), number);
    text.append(digits.data(), end.ptr);
}

}  // namespace

void JsonText::separate() {
    if (!m_isFirst) {
        m_text += ',';
    }
    m_isFirst = false;
}

JsonText& JsonText::beginObject() {
    separate();
    m_text += '{';
    m_isFirst = true;
    return *this;
}

JsonText& JsonText::endObject() {
    m_text += '}';
    m_isFirst = false;
    return *this;
}

JsonText& JsonText::beginArray() {
    separate();
    m_text += '[';
    m_isFirst = true;
    return *this;
}

JsonText& JsonText::endArray() {
    m_text += ']';
    m_isFirst = false;
    return *this;
}

JsonText& JsonText::key(std::string_view name) {
    value(name);
    m_text += ':';
    m_isFirst = true;
    return *this;
}

JsonText& JsonText::value(std::string_view text) {
    separate();
    m_text += '"';
    for (const char letter : text) {
        const auto code = static_cast<unsigned char>(letter);
        if (letter == '"' || letter == '\\') {
            m_text += '\\';
            m_text += letter;
        } else if (code < 0x20u) {
            m_text += "\\u00";
            m_text += HEX[code >> 4u];
            m_text += HEX[code & 0xFu];
        } else {
            m_text += letter;
        }
    }
    m_text += '"';
    return *this;
}

JsonText& JsonText::value(const char* text) {
    return value(std::string_view(text));
}

JsonText& JsonText::value(double number) {
    separate();
    append(m_text, static_cast<float>(number));
    return *this;
}

JsonText& JsonText::value(std::uint64_t number) {
    separate();
    append(m_text, number);
    return *this;
}

JsonText& JsonText::value(bool isSo) {
    separate();
    m_text += isSo ? "true" : "false";
    return *this;
}

JsonText& JsonText::numbers(std::span<const float> numbers) {
    beginArray();
    for (const float number : numbers) {
        value(static_cast<double>(number));
    }
    return endArray();
}

JsonText& JsonText::numbers(std::initializer_list<float> numbers) {
    return this->numbers(std::span(numbers.begin(), numbers.size()));
}

const std::string& JsonText::text() const noexcept {
    return m_text;
}

}  // namespace MakersDozen::Export
