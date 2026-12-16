#pragma once

#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Surface/Garment.h"

namespace MakersDozen::Tools::Surface {

/// The garments of one wardrobe directory, each `.mhclo` file in it a garment whose id is the file's stem.
class Wardrobe final {
public:
    /// Reads every garment in `directory`. Fails with `IO_FAILED` when the directory cannot be listed and with the
    /// garment's own error when one cannot be read.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<Wardrobe>> create(const std::filesystem::path& directory);

    /// Wraps garments that are already read, for callers that build them in code. Fails with `INVALID_ARGUMENT` when
    /// two share an id.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<Wardrobe>> fromGarments(std::vector<Garment> garments);

    /// The garment with `id`, or null.
    [[nodiscard]] const Garment* find(std::string_view id) const noexcept;

    /// Every garment, ordered by id.
    [[nodiscard]] const std::vector<Garment>& garments() const noexcept;

private:
    Wardrobe() = default;

    std::vector<Garment> m_garments;
};

}  // namespace MakersDozen::Tools::Surface
