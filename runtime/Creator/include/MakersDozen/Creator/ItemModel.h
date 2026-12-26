#pragma once

#include <memory>
#include <string_view>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Item.h"

namespace MakersDozen::Creator {

/// An item in a scene.
class ItemModel final {
public:
    /// Puts `item` in `scene`, which `renderer` draws, for a device of `tier`; all but `library` must outlive it.
    /// Returns `nullptr`, after logging the reason, when a picture or the device fails.
    [[nodiscard]] static std::unique_ptr<ItemModel> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        const Item& item,
        Junk::Render::QualityTier tier);

    ~ItemModel();
    ItemModel(const ItemModel&) = delete;
    ItemModel& operator=(const ItemModel&) = delete;

    /// Where the item is in the world.
    void setPlace(const Junk::Core::Transform& place);

    /// Shows the item closed for a `share` of 0, open for 1 and in between.
    void setOpen(float share);

    /// Multiplies its colours by `tint`.
    void setTint(const Junk::Core::Vec3& tint);

private:
    struct State;

    explicit ItemModel(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Creator
