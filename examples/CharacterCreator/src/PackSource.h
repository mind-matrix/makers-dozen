#pragma once

#include <memory>

#include "Junk/Assets/AssetSourceInterface.h"

namespace MakersDozen::CharacterCreator {

/// Where the creator reads its packs: files next to the executable natively, and the APK's `assets` directory on
/// Android. Returns `nullptr`, after logging the reason, when the source cannot be created.
[[nodiscard]] std::unique_ptr<Junk::Assets::AssetSourceInterface> createPackSource();

}  // namespace MakersDozen::CharacterCreator
