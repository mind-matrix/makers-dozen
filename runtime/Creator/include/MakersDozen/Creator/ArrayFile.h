#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MakersDozen::Creator {

/// The element types an array file stores.
enum class ArrayType : std::uint32_t {
    FLOAT32 = 0,
    UINT32 = 1,
    UINT16 = 2,
    INT16 = 3,
    UINT8 = 4,
    INT8 = 5,
};

/// The array type of the elements `T`.
template <typename T>
struct ArrayTypeOf;
template <>
struct ArrayTypeOf<float> {
    static constexpr ArrayType VALUE = ArrayType::FLOAT32;
};
template <>
struct ArrayTypeOf<std::uint32_t> {
    static constexpr ArrayType VALUE = ArrayType::UINT32;
};
template <>
struct ArrayTypeOf<std::uint16_t> {
    static constexpr ArrayType VALUE = ArrayType::UINT16;
};
template <>
struct ArrayTypeOf<std::int16_t> {
    static constexpr ArrayType VALUE = ArrayType::INT16;
};
template <>
struct ArrayTypeOf<std::uint8_t> {
    static constexpr ArrayType VALUE = ArrayType::UINT8;
};
template <>
struct ArrayTypeOf<std::int8_t> {
    static constexpr ArrayType VALUE = ArrayType::INT8;
};

/// The named arrays of a `.mdca` file, which `training/creator_export` writes and describes. Immutable.
class ArrayFile final {
public:
    /// Reads `bytes`, a whole file. Returns `nullptr`, after logging the reason, when they are not an array file of a
    /// version this library reads or an array lies outside them.
    [[nodiscard]] static std::unique_ptr<ArrayFile> create(std::vector<std::byte> bytes);

    /// The elements of the array `name`, row after row; empty, after logging the reason, when the file has no such
    /// array or it holds other elements than `T`.
    template <typename T>
    [[nodiscard]] std::span<const T> array(std::string_view name) const {
        const std::span<const std::byte> bytes = find(name, ArrayTypeOf<T>::VALUE);
        return {reinterpret_cast<const T*>(bytes.data()), bytes.size() / sizeof(T)};
    }

    /// Whether the file has an array `name`.
    [[nodiscard]] bool has(std::string_view name) const;

    /// What the integers of the array `name` are multiplied by; 1 when the file has no such array.
    [[nodiscard]] float scale(std::string_view name) const;

    /// The lines of the text `name`; empty when the file has no such array.
    [[nodiscard]] std::vector<std::string> lines(std::string_view name) const;

private:
    struct Entry {
        ArrayType m_type = ArrayType::FLOAT32;
        std::size_t m_offset = 0;
        std::size_t m_size = 0;
        float m_scale = 1.0f;
    };

    explicit ArrayFile(std::vector<std::byte> bytes);
    [[nodiscard]] std::span<const std::byte> find(std::string_view name, ArrayType type) const;

    std::vector<std::byte> m_bytes;
    std::map<std::string, Entry, std::less<>> m_entries;
};

}  // namespace MakersDozen::Creator
