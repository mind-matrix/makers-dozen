#pragma once

#include <memory>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/AttachPoints.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/ItemModelInterface.h"
#include "MakersDozen/Creator/WornAccessory.h"

namespace MakersDozen::Creator {

/// An accessory in a scene that hands put on and take off: it follows the skin of its wearer as one that stays on does,
/// and keeps its own shape elsewhere.
class HeldAccessory final : public ItemModelInterface {
public:
    /// Puts `accessory`, fitted to a body whose joints rest at `joints`, in `scene`, which `renderer` draws, for a
    /// device of `tier`; all but `library` must outlive it. Returns `nullptr`, after logging the reason, when the
    /// accessory has no `AccessoryModel::m_handling` or the device fails.
    [[nodiscard]] static std::unique_ptr<HeldAccessory> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        const FittedAccessory& accessory,
        std::span<const Junk::Core::Vec3> joints,
        Junk::Render::QualityTier tier);

    ~HeldAccessory() override;
    HeldAccessory(const HeldAccessory&) = delete;
    HeldAccessory& operator=(const HeldAccessory&) = delete;

    void show(const ItemMoment& moment) override;
    void setTint(const Junk::Core::Vec3& tint) override;

private:
    struct State;

    explicit HeldAccessory(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

/// Where on the body hands put on and take off what is `worn`.
[[nodiscard]] AttachPoint attachPointOf(const WornAccessory& worn) noexcept;

/// Where `accessory`, fitted to a body at rest, is held, in the axes it has as an item. Precondition: it has an
/// `AccessoryModel::m_handling`.
[[nodiscard]] ItemHolds holdsOf(const FittedAccessory& accessory);

}  // namespace MakersDozen::Creator
