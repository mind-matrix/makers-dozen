#pragma once

#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/SceneGraph.h"

namespace MakersDozen::Character {

/// Copies the local transforms of `entities` into `pose`, entry for entry. Returns `false`, copying nothing, when the
/// sizes differ or an entity is not alive in `scene`.
bool readLocalPose(
    const Junk::Render::SceneGraph& scene,
    std::span<const Junk::Render::Entity> entities,
    std::span<Junk::Core::Transform> pose);

/// Sets the local transforms of `entities` from `pose`, entry for entry. Returns `false`, setting nothing, when the
/// sizes differ or an entity is not alive in `scene`.
bool writeLocalPose(
    Junk::Render::SceneGraph& scene,
    std::span<const Junk::Render::Entity> entities,
    std::span<const Junk::Core::Transform> pose);

}  // namespace MakersDozen::Character
