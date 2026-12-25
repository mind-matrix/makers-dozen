#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Export {

/// `character` as a Blender file (`.blend`) of version 4.2, which later versions open too: a rig whose bones are named
/// after the joints, with all but those of `JointKind::BONE` out of sight, a mesh object per mesh, materials with
/// packed pictures, an action per clip, the first of which plays, and a studio to look at it in. `blank` is the file
/// that `training/creator_export/blend_template.py` writes. Returns nothing, after logging the reason, when `character`
/// is not complete or `blank` is not such a file.
[[nodiscard]] std::vector<std::byte> blendFile(const Character& character, std::span<const std::byte> blank);

}  // namespace MakersDozen::Export
