#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/MovingPart.h"

namespace MakersDozen::Creator {

/// Accessories as meshes for other programs, all with one material but for their glass, which has another. Each part of
/// an accessory that is of one colour and finish has a cell in the pictures of both, on whose middle its texture lies.
struct AccessoryParts {
    /// The sides of a cell and of the pictures, in texels.
    static constexpr std::uint32_t CELL = 4;
    static constexpr std::uint32_t TEXELS = 64;

    std::vector<MovingPart> m_solids{};
    std::vector<MovingPart> m_glasses{};
    /// Encoded as sRGB. The alpha is how much of what is behind it is hidden.
    ColourImage m_colours{};
    /// Red: full light. Green: roughness. Blue: metalness.
    ColourImage m_finish{};
};

/// `accessories` as such meshes, each named after its file, the side it is worn on and, when there are several of the
/// same name, a number. What is drawn up to all the way behind its place is moved inwards by up to `behind` metres.
[[nodiscard]] AccessoryParts accessoryParts(std::span<const FittedAccessory> accessories, float behind);

}  // namespace MakersDozen::Creator
