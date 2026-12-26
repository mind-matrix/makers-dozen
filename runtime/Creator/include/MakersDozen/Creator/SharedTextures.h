#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace MakersDozen::Creator {

class GpuTexture;

/// The textures that characters of one quality have in common, each held once for as long as a character needs it.
class SharedTextures final {
public:
    using Maker = std::function<std::unique_ptr<GpuTexture>()>;

    /// The texture `name`, from `make` when no character has it. `nullptr` when `make` returns that.
    [[nodiscard]] std::shared_ptr<GpuTexture> obtain(std::string_view name, const Maker& make);

private:
    std::map<std::string, std::weak_ptr<GpuTexture>, std::less<>> m_textures;
};

}  // namespace MakersDozen::Creator
