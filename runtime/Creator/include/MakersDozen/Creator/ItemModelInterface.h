#pragma once

#include <array>
#include <optional>
#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ItemShape.h"

namespace MakersDozen::Creator {

/// How an item is at a moment.
struct ItemMoment {
    /// Where it is in the world.
    Junk::Core::Transform m_place{};
    OpenShares m_open{};
    /// The arms of its wearer in the axes of the item, left first; nothing when nobody wears it.
    std::optional<std::array<ArmLine, 2>> m_arms{};
    /// The joints of the body in the axes of the item.
    std::span<const Junk::Core::Transform> m_joints{};
    /// How far it has settled on the body, from 0, where it keeps its own shape, to 1.
    float m_worn = 0.0f;
};

/// What is seen of an item in a scene.
class ItemModelInterface {
public:
    virtual ~ItemModelInterface() = default;

    /// Shows the item as it is at `moment`.
    virtual void show(const ItemMoment& moment) = 0;

    /// Multiplies its colours by `tint`, such as to show players what they can pick up.
    virtual void setTint(const Junk::Core::Vec3& tint) = 0;
};

}  // namespace MakersDozen::Creator
