#include "MakersDozen/PoseMix/PoseMix.h"

#include <algorithm>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Quat.h"

namespace MakersDozen::PoseMix {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

[[nodiscard]] float ratio(float numerator, float denominator) {
    return denominator != 0.0f ? numerator / denominator : 1.0f;
}

}  // namespace

std::vector<float> subtreeMask(const Junk::Animation::Rig& rig, std::uint32_t node, float weight) {
    const std::uint32_t count = Junk::Animation::nodeCount(rig);
    if (!Junk::Animation::isValid(rig) || node >= count) {
        return {};
    }
    std::vector<bool> inside(count, false);
    std::vector<float> mask(count, 0.0f);
    for (std::uint32_t current = node; current < count; ++current) {
        const std::uint32_t parent = rig.m_parents[current];
        inside[current] = current == node || (parent != Junk::Assets::NO_INDEX && parent >= node && inside[parent]);
        mask[current] = inside[current] ? weight : 0.0f;
    }
    return mask;
}

bool blendMasked(std::span<Transform> pose, std::span<const Transform> layer, std::span<const float> mask) {
    if (layer.size() != pose.size() || mask.size() != pose.size()) {
        return false;
    }
    for (std::size_t node = 0; node < pose.size(); ++node) {
        const float weight = std::clamp(mask[node], 0.0f, 1.0f);
        if (weight > 0.0f) {
            pose[node] = Junk::Animation::blendTransforms(pose[node], layer[node], weight);
        }
    }
    return true;
}

bool applyAdditive(
    std::span<Transform> pose,
    std::span<const Transform> additive,
    std::span<const Transform> reference,
    std::span<const float> mask) {
    if (additive.size() != pose.size() || reference.size() != pose.size() || mask.size() != pose.size()) {
        return false;
    }
    for (std::size_t node = 0; node < pose.size(); ++node) {
        const float weight = mask[node];
        if (weight == 0.0f) {
            continue;
        }
        const Transform& from = reference[node];
        const Transform& to = additive[node];
        const Quat turn =
            Junk::Core::slerp(Quat::identity(), Junk::Core::conjugate(from.rotation) * to.rotation, weight);
        const Vec3 scale{
            ratio(to.scale.x, from.scale.x), ratio(to.scale.y, from.scale.y), ratio(to.scale.z, from.scale.z)};
        Transform& target = pose[node];
        target.translation += (to.translation - from.translation) * weight;
        target.rotation = Junk::Core::normalize(target.rotation * turn);
        target.scale = target.scale * (Vec3{1.0f, 1.0f, 1.0f} + ((scale - Vec3{1.0f, 1.0f, 1.0f}) * weight));
    }
    return true;
}

}  // namespace MakersDozen::PoseMix
