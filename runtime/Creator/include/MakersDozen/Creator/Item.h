#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// The hands of a character, in the order of what there is one of for each side.
enum class Hand : std::uint8_t {
    LEFT,
    RIGHT,
};

/// Where a hand holds an item.
struct Grip {
    Hand m_hand = Hand::RIGHT;
    /// How the fingers hold it, such as `handle`; a name `HandGrasps` knows.
    std::string m_grasp{};
    /// Where the palm lies on the item, with the axes of `AttachPoint::RIGHT_PALM`.
    Junk::Core::Transform m_place{};
    /// The distance to the item around the palm, relative to `m_place`.
    DistanceField m_around{};
};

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

    /// A place on an item with a name, such as the muzzle of a rifle.
    struct Mark {
        std::string m_name{};
        Junk::Core::Transform m_place{};
    };

    /// Reads an item. Returns `nullptr`, after logging the reason, when it is incomplete.
    [[nodiscard]] static std::unique_ptr<Item> create(std::unique_ptr<ArrayFile> file);

    [[nodiscard]] std::span<const Vertex> vertices() const noexcept;
    /// The corners as they are when the item is open, such as the strap of a watch; empty when it does not open.
    [[nodiscard]] std::span<const Vertex> openVertices() const noexcept;
    [[nodiscard]] std::span<const std::uint32_t> triangles() const noexcept;
    [[nodiscard]] std::span<const std::byte> picture(Picture picture) const;

    /// Where `hand` holds the item; `nullptr` when it has no place for that hand.
    [[nodiscard]] const Grip* grip(Hand hand) const noexcept;

    /// The place on the item that lies on `point` with the axes of the point; its origin when nothing else is said.
    [[nodiscard]] Junk::Core::Transform restingOn(AttachPoint point) const noexcept;

    /// The place on the item that is called `name`.
    [[nodiscard]] std::optional<Junk::Core::Transform> mark(std::string_view name) const noexcept;
    [[nodiscard]] std::span<const Mark> marks() const noexcept;

private:
    explicit Item(std::unique_ptr<ArrayFile> file);
    [[nodiscard]] bool readMesh();
    [[nodiscard]] bool readGrips();
    [[nodiscard]] bool readPlaces();

    std::unique_ptr<ArrayFile> m_file;
    std::vector<Vertex> m_vertices;
    std::vector<Vertex> m_openVertices;
    std::vector<std::uint32_t> m_triangles;
    std::vector<Grip> m_grips;
    std::array<Junk::Core::Transform, ATTACH_POINT_COUNT> m_rests{};
    std::vector<Mark> m_marks;
};

}  // namespace MakersDozen::Creator
