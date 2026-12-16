#include "MakersDozen/Ragdoll/AnimatedRagdoll.h"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Assets/JunkFormat.h"

namespace MakersDozen::Ragdoll {
namespace {

[[nodiscard]] std::uint32_t rootOf(const Junk::Animation::Rig& rig, std::uint32_t node) {
    while (rig.m_parents[node] != Junk::Assets::NO_INDEX) {
        node = rig.m_parents[node];
    }
    return node;
}

}  // namespace

std::unique_ptr<AnimatedRagdoll> AnimatedRagdoll::create(
    Junk::SceneAnimation::SceneAnimator& animator,
    ReactionController& controller) {
    const ActiveRagdoll& ragdoll = controller.ragdoll();
    std::vector<std::uint32_t> anchors;
    anchors.reserve(ragdoll.partCount());
    for (std::uint32_t part = 0; part < ragdoll.partCount(); ++part) {
        anchors.push_back(ragdoll.node(part));
    }
    std::unique_ptr<AnimatedRagdoll> joined(new AnimatedRagdoll(animator, controller));
    AnimatedRagdoll* const self = joined.get();
    const bool installed = animator.setPoseStage(
        [self](const Junk::SceneAnimation::PoseStageInput& input) { self->stage(input); }, anchors);
    return installed ? std::move(joined) : nullptr;
}

AnimatedRagdoll::AnimatedRagdoll(Junk::SceneAnimation::SceneAnimator& animator, ReactionController& controller) :
        m_animator(animator), m_controller(controller) {
}

AnimatedRagdoll::~AnimatedRagdoll() {
    static_cast<void>(m_animator.setPoseStage({}));
}

bool AnimatedRagdoll::hasPose() const noexcept {
    return m_hasPose;
}

std::span<const Junk::Core::Transform> AnimatedRagdoll::animatedPose() const noexcept {
    return m_animated;
}

const Junk::Core::Transform& AnimatedRagdoll::place() const noexcept {
    return m_place;
}

void AnimatedRagdoll::beforeStep(float seconds) {
    if (m_hasPose) {
        m_controller.beforeStep(m_animated, m_place, seconds);
    }
}

void AnimatedRagdoll::afterStep(float seconds) {
    m_controller.afterStep(seconds);
}

void AnimatedRagdoll::stage(const Junk::SceneAnimation::PoseStageInput& input) {
    const ActiveRagdoll& ragdoll = m_controller.ragdoll();
    m_animated.assign(input.m_pose.begin(), input.m_pose.end());
    m_place = input.m_rootParents[rootOf(input.m_rig, ragdoll.node(0))];
    m_hasPose = true;
    m_controller.apply(input.m_pose, m_place);
}

}  // namespace MakersDozen::Ragdoll
