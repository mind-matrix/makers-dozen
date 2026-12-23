#include "ArrayFileWriter.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "CreatorBake";
constexpr std::string_view MAGIC = "MDCA";
constexpr std::uint32_t VERSION = 1;
constexpr std::size_t HEADER_SIZE = 12;
constexpr std::size_t ENTRY_SIZE = 64;
constexpr std::size_t NAME_SIZE = 32;
constexpr std::size_t ALIGNMENT = 16;

template <typename T>
void append(std::vector<std::byte>& out, const T& value) {
    const auto bytes = std::as_bytes(std::span(&value, 1));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

}  // namespace

float ArrayFileWriter::spanning(std::span<const float> values, float most) {
    float largest = 0.0f;
    for (const float value : values) {
        largest = std::max(largest, std::abs(value));
    }
    return largest > 0.0f ? largest / most : 1.0f;
}

bool ArrayFileWriter::write(const std::filesystem::path& path) const {
    const std::size_t start = HEADER_SIZE + ENTRY_SIZE * m_entries.size();
    std::vector<std::byte> table;
    std::vector<std::byte> blob;
    for (const Entry& entry : m_entries) {
        while ((start + blob.size()) % ALIGNMENT != 0) {
            blob.push_back(std::byte{0});
        }
        std::array<char, NAME_SIZE> name{};
        std::memcpy(name.data(), entry.m_name.data(), std::min(entry.m_name.size(), NAME_SIZE - 1));
        append(table, name);
        append(table, static_cast<std::uint32_t>(entry.m_type));
        append(table, entry.m_components);
        append(table, entry.m_rows);
        append(table, static_cast<std::uint32_t>(start + blob.size()));
        append(table, static_cast<std::uint32_t>(entry.m_bytes.size()));
        append(table, entry.m_scale);
        append(table, std::array<std::uint32_t, 2>{});
        blob.insert(blob.end(), entry.m_bytes.begin(), entry.m_bytes.end());
    }
    std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(MAGIC.data(), static_cast<std::streamsize>(MAGIC.size()));
    const std::array<std::uint32_t, 2> header{VERSION, static_cast<std::uint32_t>(m_entries.size())};
    file.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
    file.write(reinterpret_cast<const char*>(table.data()), static_cast<std::streamsize>(table.size()));
    file.write(reinterpret_cast<const char*>(blob.data()), static_cast<std::streamsize>(blob.size()));
    if (!file) {
        JUNK_LOG_ERROR(TAG, "writeFailed: reason=io, path=", path.string());
        return false;
    }
    return true;
}

}  // namespace MakersDozen::Creator
