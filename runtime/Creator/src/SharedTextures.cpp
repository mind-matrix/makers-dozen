#include "MakersDozen/Creator/SharedTextures.h"

#include "GpuResources.h"

namespace MakersDozen::Creator {

std::shared_ptr<GpuTexture> SharedTextures::obtain(std::string_view name, const Maker& make) {
    if (const auto held = m_textures.find(name); held != m_textures.end()) {
        if (std::shared_ptr<GpuTexture> texture = held->second.lock(); texture != nullptr) {
            return texture;
        }
    }
    std::shared_ptr<GpuTexture> texture = make();
    m_textures.insert_or_assign(std::string(name), texture);
    return texture;
}

}  // namespace MakersDozen::Creator
