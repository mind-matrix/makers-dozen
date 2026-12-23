#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// Collects named arrays and writes them as a file `ArrayFile` reads.
class ArrayFileWriter final {
public:
    /// Adds `values`, rows of `components` elements, under `name`, at most 31 characters long. A quantized array's
    /// values are its integers times `scale`.
    template <typename T>
    void add(std::string_view name, std::span<const T> values, std::uint32_t components, float scale = 1.0f) {
        const std::span<const std::byte> bytes = std::as_bytes(values);
        m_entries.push_back(
            {.m_name = std::string(name),
             .m_type = ArrayTypeOf<T>::VALUE,
             .m_components = components,
             .m_rows = static_cast<std::uint32_t>(values.size() / components),
             .m_scale = scale,
             .m_bytes = {bytes.begin(), bytes.end()}});
    }

    /// Adds `values` as integers `T` with the scale that spans their range.
    template <typename T>
    void addQuantized(std::string_view name, std::span<const float> values, std::uint32_t components) {
        const float scale = spanning(values, static_cast<float>(std::numeric_limits<T>::max()));
        std::vector<T> integers;
        integers.reserve(values.size());
        for (const float value : values) {
            integers.push_back(static_cast<T>(std::lround(value / scale)));
        }
        add<T>(name, integers, components, scale);
    }

    /// Writes the file. Returns `false`, after logging the reason, when it cannot be written.
    [[nodiscard]] bool write(const std::filesystem::path& path) const;

private:
    struct Entry {
        std::string m_name{};
        ArrayType m_type = ArrayType::FLOAT32;
        std::uint32_t m_components = 1;
        std::uint32_t m_rows = 0;
        float m_scale = 1.0f;
        std::vector<std::byte> m_bytes{};
    };

    [[nodiscard]] static float spanning(std::span<const float> values, float most);

    std::vector<Entry> m_entries;
};

}  // namespace MakersDozen::Creator
