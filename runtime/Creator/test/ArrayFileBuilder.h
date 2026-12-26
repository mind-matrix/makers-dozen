#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator::Testing {

/// Puts an array file together, as `training/creator_export/container.py` describes it.
class ArrayFileBuilder final {
public:
    template <typename T>
    ArrayFileBuilder& add(std::string name, const std::vector<T>& values) {
        const std::span<const std::byte> bytes = std::as_bytes(std::span(values));
        m_arrays.push_back(
            {std::move(name), static_cast<std::uint32_t>(ArrayTypeOf<T>::VALUE), {bytes.begin(), bytes.end()}});
        return *this;
    }

    ArrayFileBuilder& addText(std::string name, std::string_view text) {
        const auto* const letters = reinterpret_cast<const std::uint8_t*>(text.data());
        return add(std::move(name), std::vector<std::uint8_t>(letters, letters + text.size()));
    }

    [[nodiscard]] std::unique_ptr<ArrayFile> build() const {
        constexpr std::size_t HEADER = 12;
        constexpr std::size_t ENTRY = 64;
        constexpr std::size_t NAME = 32;
        constexpr std::size_t ALIGNMENT = 16;
        constexpr std::uint32_t VERSION = 1;
        const auto aligned = [](std::size_t size) { return (size + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT; };
        std::vector<std::byte> file(aligned(HEADER + ENTRY * m_arrays.size()));
        const auto put = [&](std::size_t at, const void* from, std::size_t size) {
            std::memcpy(file.data() + at, from, size);
        };
        const auto count = static_cast<std::uint32_t>(m_arrays.size());
        put(0, "MDCA", 4);
        put(4, &VERSION, sizeof(VERSION));
        put(8, &count, sizeof(count));
        for (std::size_t index = 0; index < m_arrays.size(); ++index) {
            const Array& array = m_arrays[index];
            const auto size = static_cast<std::uint32_t>(array.m_bytes.size());
            const std::uint32_t fields[] = {array.m_type, 1, size, static_cast<std::uint32_t>(file.size()), size};
            const float scale = 1.0f;
            const std::size_t entry = HEADER + ENTRY * index;
            put(entry, array.m_name.data(), array.m_name.size());
            put(entry + NAME, fields, sizeof(fields));
            put(entry + NAME + sizeof(fields), &scale, sizeof(scale));
            file.insert(file.end(), array.m_bytes.begin(), array.m_bytes.end());
            file.resize(aligned(file.size()));
        }
        return ArrayFile::create(std::move(file));
    }

private:
    struct Array {
        std::string m_name{};
        std::uint32_t m_type = 0;
        std::vector<std::byte> m_bytes{};
    };

    std::vector<Array> m_arrays;
};

}  // namespace MakersDozen::Creator::Testing
