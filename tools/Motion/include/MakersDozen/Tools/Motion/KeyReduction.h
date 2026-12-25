#pragma once

#include <numbers>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"

namespace MakersDozen::Tools::Motion {

/// How far a motion played from fewer keys may be from the one played from a key per frame.
struct KeyBounds {
    /// The largest turn between the two rotations of a bone relative to its parent, in radians.
    double m_rotation = 0.2 * std::numbers::pi / 180.0;
    /// The largest distance between the two places of a wrist, ankle or toe, in metres.
    double m_distance = 0.002;
};

/// The animation `toCharacterAnimation` makes of `clip`, fitted to `character`, without the keys it plays the same
/// without: at every frame, those without a key too, it stays within `bounds` of the clip. The first and the last key
/// of every track stay, and so do the keys of the bones a foot hangs from where one of its contacts starts or ends.
[[nodiscard]] Gltf::CharacterAnimation
reduceKeys(const FittedClip& clip, const Character::Skeleton& character, const KeyBounds& bounds = {});

}  // namespace MakersDozen::Tools::Motion
