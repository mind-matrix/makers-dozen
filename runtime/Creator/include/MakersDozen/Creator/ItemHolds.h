#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// The hands of a character, in the order of what there is one of for each side.
enum class Hand : std::uint8_t {
    LEFT,
    RIGHT,
};

/// What of an item opens: all of it, such as the strap of a watch, or the loop that one arm of its wearer goes through,
/// such as a strap of a backpack.
enum class Opening : std::uint8_t {
    WHOLE,
    LEFT,
    RIGHT,
};

inline constexpr std::size_t OPENING_COUNT = 3;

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

/// Where hands and bodies hold an item, in its axes.
class ItemHolds final {
public:
    /// A place on an item with a name, such as the muzzle of a rifle.
    struct Mark {
        std::string m_name{};
        Junk::Core::Transform m_place{};
    };

    /// Reads the arrays of `file` for grips, rests and marks, whose names begin with `prefix`; an item may have none.
    /// Returns nothing when they do not fit together.
    [[nodiscard]] static std::optional<ItemHolds> read(const ArrayFile& file, const std::string& prefix = {});

    /// Where `hand` holds the item; `nullptr` when it has no place for that hand.
    [[nodiscard]] const Grip* grip(Hand hand) const noexcept;

    /// The place on the item that lies on `point` with the axes of the point; its origin when nothing else is said.
    [[nodiscard]] Junk::Core::Transform restingOn(AttachPoint point) const noexcept;
    void setRest(AttachPoint point, const Junk::Core::Transform& place) noexcept;

    /// The place on the item that is called `name`.
    [[nodiscard]] std::optional<Junk::Core::Transform> mark(std::string_view name) const noexcept;
    [[nodiscard]] std::span<const Mark> marks() const noexcept;

    /// The same places on the item when it is `scale` times as large.
    [[nodiscard]] ItemHolds scaled(float scale) const;

private:
    [[nodiscard]] bool readGrips(const ArrayFile& file, const std::string& prefix);
    [[nodiscard]] bool readPlaces(const ArrayFile& file, const std::string& prefix);

    std::vector<Grip> m_grips;
    std::array<Junk::Core::Transform, ATTACH_POINT_COUNT> m_rests{};
    std::vector<Mark> m_marks;
};

}  // namespace MakersDozen::Creator
