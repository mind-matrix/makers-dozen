#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Export {

/// Rows of texels of four bytes each: red, green, blue and alpha.
struct Texels {
    std::uint32_t m_width = 0;
    std::uint32_t m_height = 0;
    /// From one row to the next, at least four bytes per texel.
    std::size_t m_bytesPerRow = 0;
    std::span<const std::byte> m_bytes{};
};

/// `texels` without their alpha as a JPEG file of `quality`, from 1 to 100. The file is empty, after the reason was
/// logged, when they do not fill their rows.
[[nodiscard]] Image jpegOf(std::string name, const Texels& texels, int quality);

/// `texels` as a PNG file. The file is empty, after the reason was logged, when they do not fill their rows.
[[nodiscard]] Image pngOf(std::string name, const Texels& texels);

}  // namespace MakersDozen::Export
