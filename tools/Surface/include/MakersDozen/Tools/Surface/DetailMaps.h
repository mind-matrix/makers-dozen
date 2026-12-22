#pragma once

#include <cstdint>

#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {

/// The direction strands run in a hair texture, as a `size` by `size` flow image for strand shading: at each pixel
/// the unit direction along which `texture`'s brightness, weighted by its alpha, changes least, averaged over about a
/// sixtieth of the image, in tangent space (red along increasing u, green toward the image's top), encoded as
/// `0.5 * d + 0.5`, blue 0.5 and alpha 1. Strands have no head or tail, so of the two opposite directions the one with
/// green at least 0.5 is kept. Where the texture shows no direction, the strands run toward the image's top. An empty
/// texture or a size of 0 gives an empty image.
[[nodiscard]] RgbaImage strandFlow(const RgbaImage& texture, std::uint32_t size);

/// A `size` by `size` tile of tangent-space normals (encoded as `0.5 * n + 0.5`, alpha 1, +Y toward the image's top)
/// for plain-woven cloth with `threads` threads each way across the tile, each thread passing alternately over and
/// under the threads it crosses, `depth` the height of a thread's rise as a share of its width. An odd count of threads
/// is rounded up to the next even one, so that the tile repeats seamlessly. A size of 0 or fewer than 2 threads gives a
/// flat tile of that size.
[[nodiscard]] RgbaImage weaveNormalTile(std::uint32_t size, std::uint32_t threads, float depth);

}  // namespace MakersDozen::Tools::Surface
