#include "MakersDozen/Creator/ArrayFile.h"

#include <array>
#include <cstring>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::string_view MAGIC = "MDCA";
constexpr std::uint32_t VERSION = 1;
constexpr std::size_t HEADER_SIZE = 12;
constexpr std::size_t ENTRY_SIZE = 64;
constexpr std::size_t NAME_SIZE = 32;
constexpr std::uint32_t TYPE_COUNT = 6;

template <typename T>
T readValue(std::span<const std::byte> bytes, std::size_t offset) {
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

}  // namespace

ArrayFile::ArrayFile(std::vector<std::byte> bytes) : m_bytes(std::move(bytes)) {
}

std::unique_ptr<ArrayFile> ArrayFile::create(std::vector<std::byte> bytes) {
    if (bytes.size() < HEADER_SIZE || std::memcmp(bytes.data(), MAGIC.data(), MAGIC.size()) != 0) {
        JUNK_LOG_ERROR(TAG, "readArraysFailed: reason=notAnArrayFile, bytes=", bytes.size());
        return nullptr;
    }
    const std::uint32_t version = readValue<std::uint32_t>(bytes, 4);
    if (version != VERSION) {
        JUNK_LOG_ERROR(TAG, "readArraysFailed: reason=version, version=", version, ", supported=", VERSION);
        return nullptr;
    }
    const std::size_t count = readValue<std::uint32_t>(bytes, 8);
    if (count > (bytes.size() - HEADER_SIZE) / ENTRY_SIZE) {
        JUNK_LOG_ERROR(TAG, "readArraysFailed: reason=truncated, arrays=", count);
        return nullptr;
    }
    std::unique_ptr<ArrayFile> file(new ArrayFile(std::move(bytes)));
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t at = HEADER_SIZE + index * ENTRY_SIZE;
        std::array<char, NAME_SIZE + 1> name{};
        std::memcpy(name.data(), file->m_bytes.data() + at, NAME_SIZE);
        const std::uint32_t type = readValue<std::uint32_t>(file->m_bytes, at + 32);
        const Entry entry{
            .m_type = static_cast<ArrayType>(type),
            .m_offset = readValue<std::uint32_t>(file->m_bytes, at + 44),
            .m_size = readValue<std::uint32_t>(file->m_bytes, at + 48),
            .m_scale = readValue<float>(file->m_bytes, at + 52)};
        if (type >= TYPE_COUNT || entry.m_offset > file->m_bytes.size() ||
            entry.m_size > file->m_bytes.size() - entry.m_offset) {
            JUNK_LOG_ERROR(TAG, "readArraysFailed: reason=badArray, name=", std::string_view(name.data()));
            return nullptr;
        }
        file->m_entries.emplace(name.data(), entry);
    }
    return file;
}

std::span<const std::byte> ArrayFile::find(std::string_view name, ArrayType type) const {
    const auto found = m_entries.find(name);
    if (found == m_entries.end() || found->second.m_type != type) {
        JUNK_LOG_ERROR(TAG, "arrayUnavailable: name=", name);
        return {};
    }
    return std::span<const std::byte>(m_bytes).subspan(found->second.m_offset, found->second.m_size);
}

bool ArrayFile::has(std::string_view name) const {
    return m_entries.contains(name);
}

float ArrayFile::scale(std::string_view name) const {
    const auto found = m_entries.find(name);
    return found == m_entries.end() ? 1.0f : found->second.m_scale;
}

std::vector<std::string> ArrayFile::lines(std::string_view name) const {
    std::vector<std::string> result;
    if (!m_entries.contains(name)) {
        return result;
    }
    std::string line;
    for (const std::uint8_t character : array<std::uint8_t>(name)) {
        if (character == '\n') {
            result.push_back(std::exchange(line, {}));
        } else {
            line.push_back(static_cast<char>(character));
        }
    }
    result.push_back(std::move(line));
    return result;
}

}  // namespace MakersDozen::Creator
