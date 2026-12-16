#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Common {

/// A read-only file of named numeric arrays, the form the Anny export script writes: the magic `MDANNY01`, a
/// little-endian 64-bit header length, a JSON header whose `arrays` entries name each array's `dtype` (`float32`,
/// `float64`, `uint8`, `uint16`, `uint32` or `int32`), `shape`, byte `offset` and `bytes`, then the array bytes.
class ArrayContainer final {
public:
    /// Reads the container at `path`. Fails with `IO_FAILED` when the file cannot be read, and `INVALID_DATA` when
    /// it is not a container or an array lies outside it.
    [[nodiscard]] static ToolResult<std::unique_ptr<ArrayContainer>> create(const std::filesystem::path& path);

    /// Parses a container held in `bytes`, failing as `create` does.
    [[nodiscard]] static ToolResult<std::unique_ptr<ArrayContainer>> create(std::vector<std::byte> bytes);

    /// The JSON header, with the `arrays` entries.
    [[nodiscard]] const nlohmann::json& header() const noexcept;

    /// The shape of the array `name`, or an empty shape when there is no such array.
    [[nodiscard]] std::vector<std::size_t> shape(std::string_view name) const;

    /// The array `name` converted to `double`, row-major. Fails with `INVALID_DATA` when there is no such array or its
    /// shape is not `expectedShape`.
    [[nodiscard]] ToolResult<std::vector<double>> doubles(
        std::string_view name,
        std::span<const std::size_t> expectedShape) const;

    /// The array `name` converted to `float`, failing as `doubles` does.
    [[nodiscard]] ToolResult<std::vector<float>> floats(
        std::string_view name,
        std::span<const std::size_t> expectedShape) const;

    /// The integer array `name` converted to `std::uint32_t`, failing as `doubles` does, and when it holds floats or a
    /// negative value.
    [[nodiscard]] ToolResult<std::vector<std::uint32_t>> unsignedIntegers(
        std::string_view name,
        std::span<const std::size_t> expectedShape) const;

private:
    struct Entry {
        std::string m_name;
        std::string m_dtype;
        std::vector<std::size_t> m_shape;
        std::size_t m_offset = 0;
        std::size_t m_bytes = 0;
    };

    ArrayContainer(std::vector<std::byte> bytes, nlohmann::json header, std::vector<Entry> entries, std::size_t data);

    [[nodiscard]] const Entry* find(std::string_view name) const;
    [[nodiscard]] ToolResult<const Entry*> checked(std::string_view name, std::span<const std::size_t> shape) const;
    [[nodiscard]] double element(const Entry& entry, std::size_t index) const;

    std::vector<std::byte> m_bytes;
    nlohmann::json m_header;
    std::vector<Entry> m_entries;
    std::size_t m_data;
};

}  // namespace MakersDozen::Tools::Common
