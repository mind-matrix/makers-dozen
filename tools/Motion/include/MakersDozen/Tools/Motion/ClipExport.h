#pragma once

#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"

namespace MakersDozen::Tools::Motion {

/// The extras key under which an exported clip records where its motion came from and when its feet touch the
/// ground.
inline constexpr const char* CLIP_EXTRAS_KEY = "md.motion";

/// The name of the clip event at each moment a foot lands; its payload is `left` or `right`.
inline constexpr const char* FOOTSTEP_EVENT = "footstep";

/// `clip` as a glTF animation of the character it was fitted to: a key per frame, a rotation track for each bone the
/// clip animates and a translation track on the root (the first of `m_animatedBones`, since a clip always animates
/// the character's root), so that the engine can take root motion from it. Neighbouring
/// keys keep the same quaternion hemisphere so that linear interpolation takes the short way. The animation's extras
/// hold the clip's provenance and foot contacts and whether it loops under `CLIP_EXTRAS_KEY`, and a `FOOTSTEP_EVENT`
/// clip event under `junk.events` at each frame where a foot touches the ground after a frame where neither of its
/// points did.
[[nodiscard]] Gltf::CharacterAnimation toCharacterAnimation(const FittedClip& clip);

}  // namespace MakersDozen::Tools::Motion
