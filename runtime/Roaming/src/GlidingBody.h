#pragma once

#include <cstdint>
#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/CharacterController.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"

namespace MakersDozen::Roaming {

/// The measures of a `GlidingBody`, in metres.
struct GlidingBodyDesc {
    Junk::Core::Vec3 m_feet{};
    float m_radius = 0.26f;
    float m_height = 1.75f;
    /// What is lower than this over the feet is not in its way.
    float m_clears = 0.36f;
    std::uint8_t m_layer = 0;
};

/// The body of a character in a physics world, which walls stop and which slides along them. It hovers over its feet,
/// so that no step is in its way, and whoever moves it says how high the feet are.
class GlidingBody final {
public:
    /// Puts a body into `world`, which has to outlive it. Returns `nullptr`, after logging the reason, when the
    /// measures are none of a person or the world is full.
    [[nodiscard]] static std::unique_ptr<GlidingBody> create(
        Junk::Physics::PhysicsWorld& world,
        const GlidingBodyDesc& desc);

    [[nodiscard]] const Junk::Core::Vec3& feet() const noexcept;
    /// Puts the feet at `feet`, whatever is there.
    void put(const Junk::Core::Vec3& feet);
    /// Goes for `seconds` as `velocity` says along x and z, as far as there is room, and returns where the feet are
    /// then.
    const Junk::Core::Vec3& glide(const Junk::Core::Vec3& velocity, float seconds);

    /// What rays and shapes meet of it.
    [[nodiscard]] Junk::Physics::BodyId body() const;

private:
    GlidingBody(std::unique_ptr<Junk::Physics::CharacterController> controller, const GlidingBodyDesc& desc);

    std::unique_ptr<Junk::Physics::CharacterController> m_controller;
    Junk::Core::Vec3 m_feet{};
    Junk::Core::Vec3 m_lift{};
    /// How much lower the body goes against an edge that the round of its bottom would slide up, in metres.
    float m_lowers = 0.0f;
};

}  // namespace MakersDozen::Roaming
