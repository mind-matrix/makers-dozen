/// \file
/// The textures a surface is laid out from.
#pragma once

#include <cstdint>
#include <vector>

#include "Junk/Rhi/ResourceHandle.h"

namespace MakersDozen::Creator {

/// The textures of a surface, which may have to be made first. They are released with their owner.
class SurfaceMapsInterface {
public:
    virtual ~SurfaceMapsInterface() = default;

    /// Goes on making them for a moment. Returns whether something is left to do.
    virtual bool step() = 0;

    /// The textures, in the order the shader of the surface binds them; none, after the reason was logged, when they
    /// could not be made. Precondition: `step` has returned `false`.
    [[nodiscard]] virtual std::vector<Junk::Rhi::TextureViewHandle> views() const = 0;

    /// The side of a square texture that shows all they hold, in texels. Precondition: `step` has returned `false`.
    [[nodiscard]] virtual std::uint32_t side() const noexcept = 0;
};

}  // namespace MakersDozen::Creator
