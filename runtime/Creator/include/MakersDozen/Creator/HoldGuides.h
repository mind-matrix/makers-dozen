#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/SceneGraph.h"

namespace MakersDozen::Creator {

/// Marks in a scene that show developers where things are carried, held and touched. Each is a ball with a long arm
/// away from the surface it lies on and a short one up, or towards the fingers. Marks are seen through what is up to 35
/// cm in front of them.
class HoldGuides final {
public:
    enum class Kind : std::uint8_t {
        /// A place of the body where things are carried.
        POINT,
        /// Where a palm lies on an item.
        GRIP,
        /// Where an item has just changed hands.
        HANDOVER,
        /// Where a hand or a foot touches the surroundings.
        CONTACT,
    };

    struct Mark {
        /// Where it is in the world.
        Junk::Core::Transform m_place{};
        Kind m_kind = Kind::POINT;
    };

    /// Lets marks appear in `scene`, which `renderer` draws; all but `library` must outlive it. Returns `nullptr`,
    /// after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<HoldGuides> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene);

    ~HoldGuides();
    HoldGuides(const HoldGuides&) = delete;
    HoldGuides& operator=(const HoldGuides&) = delete;

    /// Shows `marks` in place of those before.
    void show(std::span<const Mark> marks);

private:
    struct State;

    explicit HoldGuides(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Creator
