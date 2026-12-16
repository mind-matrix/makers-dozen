#include "MakersDozen/Tools/Surface/Wardrobe.h"

#include <algorithm>
#include <string>
#include <system_error>
#include <utility>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::string_view PROXY_EXTENSION = ".mhclo";

using Common::ToolErrorCode;
using Common::ToolResult;

}  // namespace

ToolResult<std::unique_ptr<Wardrobe>> Wardrobe::create(const std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::directory_iterator entries(directory, error);
    if (error) {
        return Common::toolFailure<std::unique_ptr<Wardrobe>>(
            ToolErrorCode::IO_FAILED, "cannot list wardrobe " + directory.string() + ": " + error.message());
    }
    std::vector<std::filesystem::path> proxies;
    for (const std::filesystem::directory_entry& entry : entries) {
        if (entry.is_regular_file(error) && entry.path().extension() == PROXY_EXTENSION) {
            proxies.push_back(entry.path());
        }
    }
    std::vector<Garment> garments;
    for (const std::filesystem::path& proxy : proxies) {
        ToolResult<Garment> garment = loadGarment(proxy);
        if (!garment) {
            return ToolResult<std::unique_ptr<Wardrobe>>::failure(garment.error());
        }
        garments.push_back(std::move(garment.value()));
    }
    return fromGarments(std::move(garments));
}

ToolResult<std::unique_ptr<Wardrobe>> Wardrobe::fromGarments(std::vector<Garment> garments) {
    std::ranges::sort(garments, {}, &Garment::m_id);
    for (std::size_t i = 1; i < garments.size(); ++i) {
        if (garments[i].m_id == garments[i - 1].m_id) {
            return Common::toolFailure<std::unique_ptr<Wardrobe>>(
                ToolErrorCode::INVALID_ARGUMENT, "two garments share the id " + garments[i].m_id);
        }
    }
    std::unique_ptr<Wardrobe> wardrobe(new Wardrobe());
    wardrobe->m_garments = std::move(garments);
    return ToolResult<std::unique_ptr<Wardrobe>>::success(std::move(wardrobe));
}

const Garment* Wardrobe::find(std::string_view id) const noexcept {
    const auto found = std::ranges::lower_bound(m_garments, id, {}, &Garment::m_id);
    if (found == m_garments.end() || found->m_id != id) {
        return nullptr;
    }
    return &*found;
}

const std::vector<Garment>& Wardrobe::garments() const noexcept {
    return m_garments;
}

}  // namespace MakersDozen::Tools::Surface
