#include "PackSource.h"

#include <memory>

#include "Junk/Assets/AssetSourceInterface.h"
#include "Junk/Assets/MappedAssetSource.h"
#include "Junk/Platform/ExecutableDirectory.h"

namespace MakersDozen::CharacterCreator {

std::unique_ptr<Junk::Assets::AssetSourceInterface> createPackSource() {
    return Junk::Assets::MappedAssetSource::create(Junk::Platform::executableDirectory());
}

}  // namespace MakersDozen::CharacterCreator
