#include "MakersDozen/Character/ScenePose.h"

#include <algorithm>
#include <cstddef>

namespace MakersDozen::Character {

namespace {

bool allAlive(const Junk::Render::SceneGraph& scene, std::span<const Junk::Render::Entity> entities) {
    return std::ranges::all_of(
        entities, [&scene](Junk::Render::Entity entity) { return scene.localTransform(entity) != nullptr; });
}

}  // namespace

bool readLocalPose(
    const Junk::Render::SceneGraph& scene,
    std::span<const Junk::Render::Entity> entities,
    std::span<Junk::Core::Transform> pose) {
    if (entities.size() != pose.size() || !allAlive(scene, entities)) {
        return false;
    }
    for (std::size_t node = 0; node < entities.size(); ++node) {
        pose[node] = *scene.localTransform(entities[node]);
    }
    return true;
}

bool writeLocalPose(
    Junk::Render::SceneGraph& scene,
    std::span<const Junk::Render::Entity> entities,
    std::span<const Junk::Core::Transform> pose) {
    if (entities.size() != pose.size() || !allAlive(scene, entities)) {
        return false;
    }
    for (std::size_t node = 0; node < entities.size(); ++node) {
        scene.setLocalTransform(entities[node], pose[node]);
    }
    return true;
}

}  // namespace MakersDozen::Character
