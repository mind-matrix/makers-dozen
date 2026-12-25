#pragma once

#include <cstddef>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Export {

/// `character` as a binary glTF 2.0 file (`.glb`) with everything in it: a skin per mesh with the joints it needs, and
/// an animation per clip. Points that nothing is drawn from are left out. Returns nothing, after logging the reason,
/// when `character` is not complete.
[[nodiscard]] std::vector<std::byte> gltfFile(const Character& character);

}  // namespace MakersDozen::Export
