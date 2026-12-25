#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MakersDozen::Export {

/// What names a block of a Blender file, and what its pointers hold.
using BlendAddress = std::uint64_t;

/// Structures of one type, one after the other, as Blender had them in memory.
struct BlendBlock {
    std::uint32_t m_code = 0;
    BlendAddress m_address = 0;
    /// Its place among the types of the file.
    std::uint32_t m_type = 0;
    std::uint32_t m_count = 1;
    std::vector<std::byte> m_bytes{};
};

/// A data-block, such as a mesh or a material, and the blocks that belong to it.
struct BlendUnit {
    /// The first is the head. All stay where they are when others are added at the end.
    std::deque<BlendBlock> m_blocks{};

    [[nodiscard]] BlendBlock& head() {
        return m_blocks.front();
    }
    [[nodiscard]] const BlendBlock& head() const {
        return m_blocks.front();
    }
};

/// A Blender file that is not compressed, of a version between 2.5 and 4.5 with eight bytes to a pointer. Members of
/// structures are named by paths like `ldata.totlayer` and found through the file's own description of its types, so
/// that no layout has to be known. When the file lacks a type, a member or a data-block that is asked for, nothing is
/// done, and the document counts as broken from then on.
class BlendDocument final {
public:
    /// Reads `file`. Returns nothing, after logging the reason, when it is no such file.
    [[nodiscard]] static std::optional<BlendDocument> read(std::span<const std::byte> file);

    /// The data-block `name`, which starts with the two letters of its kind, as in `MESurface`, or `nullptr`.
    [[nodiscard]] BlendUnit* find(std::string_view name);

    /// Takes the data-block `name` out of the file.
    [[nodiscard]] BlendUnit take(std::string_view name);

    /// Adds `unit` to the file.
    void add(BlendUnit unit);

    /// `unit` under the name `name`, with addresses of its own.
    [[nodiscard]] BlendUnit copy(const BlendUnit& unit, std::string_view name);

    /// `count` structures of `type` that are all zero.
    [[nodiscard]] BlendBlock make(std::string_view type, std::size_t count = 1);

    /// A block of `bytes` without a structure.
    [[nodiscard]] BlendBlock makeRaw(std::span<const std::byte> bytes);

    template <typename Number>
    [[nodiscard]] BlendBlock makeNumbers(std::span<const Number> numbers) {
        return makeRaw(std::as_bytes(numbers));
    }

    /// Whether `block` holds structures of `type`.
    [[nodiscard]] bool isA(const BlendBlock& block, std::string_view type) const;

    /// The first block of `unit` that holds structures of `type` and whose member `path` is the text `text`, or
    /// `nullptr`.
    [[nodiscard]] BlendBlock*
    findIn(BlendUnit& unit, std::string_view type, std::string_view path, std::string_view text);

    /// Sets the member `path` of the structure `at` of `block` to a `Number` of its size, in an array its `place`.
    template <typename Number>
    void set(BlendBlock& block, std::string_view path, const Number& value, std::size_t at = 0, std::size_t place = 0) {
        if (std::byte* const start = placeOf(block, path, at, place, sizeof(Number)); start != nullptr) {
            std::memcpy(start, &value, sizeof(Number));
        }
    }

    template <typename Number>
    [[nodiscard]] Number get(BlendBlock& block, std::string_view path, std::size_t at = 0, std::size_t place = 0) {
        Number value{};
        if (const std::byte* const start = placeOf(block, path, at, place, sizeof(Number)); start != nullptr) {
            std::memcpy(&value, start, sizeof(Number));
        }
        return value;
    }

    /// Sets the member `path` to `text`, shortened to what fits.
    void setText(BlendBlock& block, std::string_view path, std::string_view text, std::size_t at = 0);
    [[nodiscard]] std::string text(BlendBlock& block, std::string_view path, std::size_t at = 0);

    /// Makes the list `path` of `owner` hold `items`, blocks of one structure each with members `next` and `prev`.
    void setList(BlendBlock& owner, std::string_view path, std::span<BlendBlock* const> items);

    /// The file with all its data-blocks, or nothing when it is broken.
    [[nodiscard]] std::vector<std::byte> write() const;

private:
    /// A member of a structure.
    struct Field {
        std::string m_name{};
        std::size_t m_type = 0;
        std::size_t m_offset = 0;
        /// The size of one place of an array, and how many places there are.
        std::size_t m_size = 0;
        std::size_t m_places = 1;
        bool m_isPointer = false;
    };
    struct Type {
        std::string m_name{};
        std::size_t m_size = 0;
        std::vector<Field> m_fields{};
    };
    struct Member {
        std::size_t m_offset = 0;
        std::size_t m_size = 0;
        std::size_t m_places = 1;
    };

    BlendDocument() = default;

    bool readTypes(std::span<const std::byte> description);
    [[nodiscard]] BlendAddress newAddress();
    /// Logs that the file lacks `name` the first time, and breaks the document.
    void lack(std::string_view name);
    [[nodiscard]] std::optional<Member> memberOf(std::size_t type, std::string_view path);
    /// Where the member lies whose places have `size`, or `nullptr`.
    [[nodiscard]] std::byte*
    placeOf(BlendBlock& block, std::string_view path, std::size_t at, std::size_t place, std::size_t size);
    void appendPointers(std::size_t type, std::size_t offset, std::vector<std::size_t>& out) const;

    std::vector<std::byte> m_header{};
    std::vector<Type> m_types{};
    std::vector<BlendUnit> m_units{};
    /// The description of the types, which ends the file.
    BlendBlock m_description{};
    BlendAddress m_nextAddress = 0;
    bool m_isBroken = false;
};

}  // namespace MakersDozen::Export
