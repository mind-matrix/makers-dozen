#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/ItemHolds.h"

namespace MakersDozen::Creator {

/// How an item looks and where it is held, whoever has it: what `creator_kit.py item` makes of a model.
class Item final {
public:
    /// A corner of the triangles.
    struct Vertex {
        Junk::Core::Vec3 m_position{};
        std::array<std::int8_t, 4> m_normal{};
        /// Along x of the pictures, then the side of y.
        std::array<std::int8_t, 4> m_tangent{};
        std::array<std::uint16_t, 2> m_uv{};
    };

    /// The pictures of the material, each a JPEG file.
    enum class Picture : std::uint8_t {
        COLOURS,
        NORMALS,
        /// Green says how rough and blue how metallic the item is.
        FINISH,
    };

    /// Reads an item. Returns `nullptr`, after logging the reason, when it is incomplete.
    [[nodiscard]] static std::unique_ptr<Item> create(std::unique_ptr<ArrayFile> file);

    [[nodiscard]] std::span<const Vertex> vertices() const noexcept;
    /// The corners as they are when `opening` is open; empty when the item has none.
    [[nodiscard]] std::span<const Vertex> openVertices(Opening opening = Opening::WHOLE) const noexcept;
    [[nodiscard]] std::span<const std::uint32_t> triangles() const noexcept;
    [[nodiscard]] std::span<const std::byte> picture(Picture picture) const;

    /// Where it is held.
    [[nodiscard]] const std::shared_ptr<const ItemHolds>& holds() const noexcept;

private:
    explicit Item(std::unique_ptr<ArrayFile> file);
    [[nodiscard]] bool readMesh();

    std::unique_ptr<ArrayFile> m_file;
    std::vector<Vertex> m_vertices;
    std::array<std::vector<Vertex>, OPENING_COUNT> m_openVertices;
    std::vector<std::uint32_t> m_triangles;
    std::shared_ptr<const ItemHolds> m_holds;
};

}  // namespace MakersDozen::Creator
