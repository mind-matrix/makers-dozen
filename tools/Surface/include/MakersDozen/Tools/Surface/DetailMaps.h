#pragma once

#include <cstdint>

#include "MakersDozen/Tools/Surface/Image.h"

namespace MakersDozen::Tools::Surface {

/// A `size` by `size` tile of tangent-space normals (encoded as `0.5 * n + 0.5`, alpha 1, +Y toward the image's top)
/// for plain-woven cloth with `threads` threads each way across the tile, each thread passing alternately over and
/// under the threads it crosses, `depth` the height of a thread's rise as a share of its width. An odd count of threads
/// is rounded up to the next even one, so that the tile repeats seamlessly. A size of 0 or fewer than 2 threads gives a
/// flat tile of that size.
[[nodiscard]] RgbaImage weaveNormalTile(std::uint32_t size, std::uint32_t threads, float depth);

}  // namespace MakersDozen::Tools::Surface
