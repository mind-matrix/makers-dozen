#pragma once

#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"

namespace MakersDozen::Tools::Motion {

/// The extras key under which an exported clip records where its motion came from and when its feet touch the
/// ground.
inline constexpr const char* CLIP_EXTRAS_KEY = "md.motion";

/// `clip` as a glTF animation of the character it was fitted to: a key per frame, a rotation track for each bone the
/// clip animates and a translation track on the root (the first of `m_animatedBones`, since a clip always animates
/// the character's root), so that the engine can take root motion from it. Neighbouring
/// keys keep the same quaternion hemisphere so that linear interpolation takes the short way. The animation's extras
/// hold the clip's provenance and foot contacts under `CLIP_EXTRAS_KEY`.
[[nodiscard]] Gltf::CharacterAnimation toCharacterAnimation(const FittedClip& clip);

}  // namespace MakersDozen::Tools::Motion
