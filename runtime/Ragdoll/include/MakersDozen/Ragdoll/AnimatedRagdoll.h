#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "MakersDozen/Ragdoll/ReactionController.h"

namespace MakersDozen::Ragdoll {

/// Joins a character's ragdoll to the scene animator that poses it. The animator's pose stage takes the pose its clips
/// leave as the animation the ragdoll follows, and blends the bodies into it by the reaction controller's weights
/// before the constraints apply, so foot placement and look-at work on the pose the character shows. The ragdoll is
/// placed by the world transform the rig's root hangs from in the scene. Each frame the application calls
/// `beforeStep`, steps the physics world, calls `afterStep` and then updates the animator; the bodies follow the
/// animation of the update before. Owns the animator's pose stage while it lives and must be destroyed before the
/// animator and the controller.
class AnimatedRagdoll final {
public:
    /// Installs the pose stage on `animator`, driving the anchor nodes of `controller`'s ragdoll. Returns `nullptr`,
    /// changing nothing, when an anchor node is not a node of the animator's rig.
    [[nodiscard]] static std::unique_ptr<AnimatedRagdoll> create(
        Junk::SceneAnimation::SceneAnimator& animator,
        ReactionController& controller);

    ~AnimatedRagdoll();
    AnimatedRagdoll(const AnimatedRagdoll&) = delete;
    AnimatedRagdoll& operator=(const AnimatedRagdoll&) = delete;
    AnimatedRagdoll(AnimatedRagdoll&&) = delete;
    AnimatedRagdoll& operator=(AnimatedRagdoll&&) = delete;

    /// Whether the animator has posed the character since this was created, so that the ragdoll has a pose to follow.
    [[nodiscard]] bool hasPose() const noexcept;
    /// The pose the clips left at the last update that posed the character, before the bodies were blended in.
    [[nodiscard]] std::span<const Junk::Core::Transform> animatedPose() const noexcept;
    /// The world transform the rig's root hung from at that update.
    [[nodiscard]] const Junk::Core::Transform& place() const noexcept;

    /// Drives the ragdoll towards the animated pose at its place over the coming `seconds` of simulation (see
    /// `ReactionController::beforeStep`). Does nothing before the first pose.
    void beforeStep(float seconds);
    /// Lets the controller read the step (see `ReactionController::afterStep`).
    void afterStep(float seconds);

private:
    AnimatedRagdoll(Junk::SceneAnimation::SceneAnimator& animator, ReactionController& controller);

    void stage(const Junk::SceneAnimation::PoseStageInput& input);

    Junk::SceneAnimation::SceneAnimator& m_animator;
    ReactionController& m_controller;
    std::vector<Junk::Core::Transform> m_animated;
    Junk::Core::Transform m_place{};
    bool m_hasPose = false;
};

}  // namespace MakersDozen::Ragdoll
