#include "PackSource.h"

#include <memory>

#include "Junk/Assets/AndroidAssetSource.h"
#include "Junk/Assets/AssetSourceInterface.h"
#include "Junk/Platform/AndroidAssetManager.h"

namespace MakersDozen::CharacterCreator {

std::unique_ptr<Junk::Assets::AssetSourceInterface> createPackSource() {
    return Junk::Assets::AndroidAssetSource::create(Junk::Platform::androidAssetManager(), {});
}

}  // namespace MakersDozen::CharacterCreator
