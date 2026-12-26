#pragma once

#include <array>
#include <optional>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ItemHolds.h"

namespace MakersDozen::Creator {

/// The points of a surface with their directions.
struct ItemSurface {
    std::vector<Junk::Core::Vec3> m_positions{};
    std::vector<Junk::Core::Vec3> m_normals{};
    /// Along x of the pictures; none for a surface without.
    std::vector<Junk::Core::Vec3> m_tangents{};
};

/// The shoulder, elbow, wrist and palm of an arm.
using ArmLine = std::array<Junk::Core::Vec3, 4>;

/// How open each `Opening` of an item is, from 0 to 1.
using OpenShares = std::array<float, OPENING_COUNT>;

/// How an item changes its shape while it opens.
class ItemShape final {
public:
    /// `opened` is the item with each `Opening` alone open; without points where it has none. All have as many points
    /// as `closed`.
    ItemShape(ItemSurface closed, std::array<ItemSurface, OPENING_COUNT> opened);

    [[nodiscard]] const ItemSurface& closed() const noexcept;
    [[nodiscard]] bool opens(Opening opening) const noexcept;

    /// Opens `surface`, which is about as `closed`, as far as `shares` say. The loop around an arm slides along the
    /// arm and off the hand before it hangs loose; without `arms`, which are in the axes of the item, left first, it
    /// goes the shortest way.
    void open(
        ItemSurface& surface,
        const OpenShares& shares,
        const std::optional<std::array<ArmLine, 2>>& arms = std::nullopt) const;

private:
    struct Loop {
        /// How much each point goes along with the loop instead of staying where it is fastened.
        std::vector<float> m_shares{};
        Junk::Core::Vec3 m_middle{};
    };

    /// Slides the loop `opening` of `surface` a `share` of its way along `arm`.
    void slide(ItemSurface& surface, const Loop& loop, float share, const ArmLine& arm) const;

    ItemSurface m_closed;
    std::array<ItemSurface, OPENING_COUNT> m_opened;
    std::array<Loop, OPENING_COUNT> m_loops{};
};

}  // namespace MakersDozen::Creator
