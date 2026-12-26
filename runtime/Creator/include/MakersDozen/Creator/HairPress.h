#pragma once

#include <memory>
#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/DirectionMap.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// Lays the hair of a head flat under something worn on it, such as a hat.
class HairPress final {
public:
    /// How high hair may stand above the skin of the head it was measured on, in metres, in every direction from the
    /// middle of that.
    struct Room {
        Junk::Core::Vec3 m_middle{};
        DirectionMap m_heights;
    };

    /// `placed` takes the head that `room` was measured on, with what is worn on it, to the head whose hair is
    /// pressed. Precondition: `room` is not `nullptr`.
    HairPress(std::shared_ptr<const Room> room, const Junk::Core::Transform& placed);

    /// How high hair may stand at `point`.
    [[nodiscard]] float roomAt(const Junk::Core::Vec3& point) const;

    /// Moves those of `points` towards the middle of the head that are further from `skin` than there is room.
    void press(std::span<Junk::Core::Vec3> points, const SkinDistanceInterface& skin) const;

private:
    std::shared_ptr<const Room> m_room;
    Junk::Core::Transform m_placed;
};

}  // namespace MakersDozen::Creator
