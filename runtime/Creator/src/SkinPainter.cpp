#include "MakersDozen/Creator/SkinPainter.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "stb_image.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t CHANNELS = 4;
constexpr std::size_t KEPT_IMAGES = 6;
constexpr float YOUNG_YEARS = 25.0f;
constexpr float MIDDLE_YEARS = 50.0f;
constexpr float OLD_YEARS = 75.0f;
constexpr float SMALLEST_SHARE = 0.03f;
constexpr float DARKEST = 2.0f;
constexpr std::size_t LEVELS = 256;
constexpr std::size_t DENSITY_STEPS = 4096;

/// The optical density of every 8 bit level, as an integer: `-log(level / 255)` with the darkest at `DARKEST` levels.
struct DensityTable {
    std::array<float, LEVELS> m_density{};
    std::array<std::uint8_t, DENSITY_STEPS> m_level{};
    float m_most = 0.0f;
};

const DensityTable& densityTable() {
    static const DensityTable TABLE = [] {
        DensityTable table;
        table.m_most = -std::log(DARKEST / 255.0f);
        for (std::size_t level = 0; level < LEVELS; ++level) {
            const float value = std::max(static_cast<float>(level), DARKEST) / 255.0f;
            table.m_density[level] = -std::log(value) / table.m_most * static_cast<float>(DENSITY_STEPS - 1);
        }
        for (std::size_t step = 0; step < DENSITY_STEPS; ++step) {
            const float density = static_cast<float>(step) / static_cast<float>(DENSITY_STEPS - 1) * table.m_most;
            table.m_level[step] = static_cast<std::uint8_t>(std::lround(std::exp(-density) * 255.0f));
        }
        return table;
    }();
    return TABLE;
}

const std::array<float, LEVELS>& lightTable() {
    static const std::array<float, LEVELS> TABLE = [] {
        std::array<float, LEVELS> table{};
        for (std::size_t level = 0; level < LEVELS; ++level) {
            const float value = static_cast<float>(level) / 255.0f;
            table[level] = value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        }
        return table;
    }();
    return TABLE;
}

std::uint8_t encodeLight(float light) {
    const float value = light <= 0.0031308f ? light * 12.92f : 1.055f * std::pow(light, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

const std::array<std::uint8_t, DENSITY_STEPS>& encodeTable() {
    static const std::array<std::uint8_t, DENSITY_STEPS> TABLE = [] {
        std::array<std::uint8_t, DENSITY_STEPS> table{};
        for (std::size_t step = 0; step < DENSITY_STEPS; ++step) {
            const float root = static_cast<float>(step) / static_cast<float>(DENSITY_STEPS - 1);
            table[step] = encodeLight(root * root);
        }
        return table;
    }();
    return TABLE;
}

}  // namespace

std::optional<ColourImage> decodeImage(std::span<const std::byte> file) {
    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* texels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(file.data()),
        static_cast<int>(file.size()),
        &width,
        &height,
        &channels,
        static_cast<int>(CHANNELS));
    if (texels == nullptr) {
        JUNK_LOG_ERROR(TAG, "decodeImageFailed: reason=", std::string_view(stbi_failure_reason()));
        return std::nullopt;
    }
    ColourImage image{
        .m_width = static_cast<std::uint32_t>(width), .m_height = static_cast<std::uint32_t>(height), .m_texels = {}};
    image.m_texels.assign(
        texels, texels + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * CHANNELS);
    stbi_image_free(texels);
    return image;
}

std::vector<ColourImage> mipLevels(const ColourImage& image, bool encoded) {
    std::vector<ColourImage> levels;
    const std::array<float, LEVELS>& light = lightTable();
    const std::array<std::uint8_t, DENSITY_STEPS>& encode = encodeTable();
    const ColourImage* above = &image;
    while (above->m_width > 1 || above->m_height > 1) {
        ColourImage level{
            .m_width = std::max(above->m_width / 2, 1u), .m_height = std::max(above->m_height / 2, 1u), .m_texels = {}};
        level.m_texels.resize(static_cast<std::size_t>(level.m_width) * level.m_height * CHANNELS);
        for (std::uint32_t y = 0; y < level.m_height; ++y) {
            const std::uint32_t y0 = std::min(y * 2, above->m_height - 1);
            const std::uint32_t y1 = std::min(y * 2 + 1, above->m_height - 1);
            for (std::uint32_t x = 0; x < level.m_width; ++x) {
                const std::uint32_t x0 = std::min(x * 2, above->m_width - 1);
                const std::uint32_t x1 = std::min(x * 2 + 1, above->m_width - 1);
                const auto texel = [&](std::uint32_t atX, std::uint32_t atY) {
                    return above->m_texels.data() + (static_cast<std::size_t>(atY) * above->m_width + atX) * CHANNELS;
                };
                const std::array corners{texel(x0, y0), texel(x1, y0), texel(x0, y1), texel(x1, y1)};
                std::uint8_t* out =
                    level.m_texels.data() + (static_cast<std::size_t>(y) * level.m_width + x) * CHANNELS;
                for (std::size_t channel = 0; channel < CHANNELS; ++channel) {
                    if (encoded && channel < 3) {
                        const float mean = 0.25f * (light[corners[0][channel]] + light[corners[1][channel]] +
                                                    light[corners[2][channel]] + light[corners[3][channel]]);
                        out[channel] = encode[static_cast<std::size_t>(
                            std::sqrt(mean) * static_cast<float>(DENSITY_STEPS - 1) + 0.5f)];
                    } else {
                        const std::uint32_t sum = static_cast<std::uint32_t>(corners[0][channel]) +
                                                  corners[1][channel] + corners[2][channel] + corners[3][channel];
                        out[channel] = static_cast<std::uint8_t>((sum + 2) / 4);
                    }
                }
            }
        }
        levels.push_back(std::move(level));
        above = &levels.back();
    }
    return levels;
}

std::vector<SkinShare> skinShares(const CharacterRecipe& recipe) {
    const float years = std::clamp(recipe.m_ageYears, YOUNG_YEARS, OLD_YEARS);
    const float toMiddle = std::clamp((years - YOUNG_YEARS) / (MIDDLE_YEARS - YOUNG_YEARS), 0.0f, 1.0f);
    const float toOld = std::clamp((years - MIDDLE_YEARS) / (OLD_YEARS - MIDDLE_YEARS), 0.0f, 1.0f);
    const std::array<std::pair<std::string_view, float>, 3> ages{
        {{"young", 1.0f - toMiddle}, {"middle", toMiddle - toOld}, {"old", toOld}}};
    const float sum = recipe.m_african + recipe.m_asian + recipe.m_caucasian;
    const auto share = [&](float part) { return sum > 0.0f ? part / sum : 1.0f / 3.0f; };
    const std::array<std::pair<std::string_view, float>, 3> ancestries{
        {{"african", share(recipe.m_african)},
         {"asian", share(recipe.m_asian)},
         {"caucasian", share(recipe.m_caucasian)}}};
    const std::array<std::pair<std::string_view, float>, 2> sexes{
        {{"male", 1.0f - recipe.m_gender}, {"female", recipe.m_gender}}};
    std::vector<SkinShare> shares;
    float kept = 0.0f;
    for (const auto& [age, ageShare] : ages) {
        for (const auto& [ancestry, ancestryShare] : ancestries) {
            for (const auto& [sex, sexShare] : sexes) {
                const float part = ageShare * ancestryShare * sexShare;
                if (part >= SMALLEST_SHARE) {
                    shares.push_back(
                        {.m_name = std::string(age) + "_" + std::string(ancestry) + "_" + std::string(sex),
                         .m_share = part});
                    kept += part;
                }
            }
        }
    }
    for (SkinShare& part : shares) {
        part.m_share /= kept;
    }
    std::ranges::stable_sort(shares, std::ranges::greater{}, &SkinShare::m_share);
    return shares;
}

void SkinPainter::addSkin(const std::string& name, std::vector<std::byte> file) {
    m_files[name] = std::move(file);
    m_decoded.erase(name);
}

bool SkinPainter::has(std::span<const SkinShare> shares) const {
    return std::ranges::all_of(shares, [&](const SkinShare& share) { return m_files.contains(share.m_name); });
}

const ColourImage* SkinPainter::decoded(const std::string& name) {
    const auto found = m_decoded.find(name);
    if (found != m_decoded.end()) {
        found->second.m_lastUse = ++m_use;
        return &found->second.m_image;
    }
    const auto file = m_files.find(name);
    if (file == m_files.end()) {
        JUNK_LOG_ERROR(TAG, "mixSkinFailed: reason=notAdded, skin=", std::string_view(name));
        return nullptr;
    }
    std::optional<ColourImage> image = decodeImage(file->second);
    if (!image.has_value()) {
        return nullptr;
    }
    return &m_decoded.insert_or_assign(name, Decoded{.m_image = std::move(*image), .m_lastUse = ++m_use})
                .first->second.m_image;
}

std::optional<ColourImage> SkinPainter::mix(std::span<const SkinShare> shares) {
    const DensityTable& table = densityTable();
    ColourImage result;
    std::vector<float> density;
    for (const SkinShare& share : shares) {
        const ColourImage* image = decoded(share.m_name);
        if (image == nullptr) {
            return std::nullopt;
        }
        if (shares.size() == 1) {
            return *image;
        }
        if (density.empty()) {
            result.m_width = image->m_width;
            result.m_height = image->m_height;
            density.assign(static_cast<std::size_t>(image->m_width) * image->m_height * 3, 0.0f);
        }
        if (image->m_width != result.m_width || image->m_height != result.m_height) {
            JUNK_LOG_ERROR(TAG, "mixSkinFailed: reason=size, skin=", std::string_view(share.m_name));
            return std::nullopt;
        }
        std::array<float, LEVELS> scaled{};
        std::ranges::transform(table.m_density, scaled.begin(), [&](float value) { return value * share.m_share; });
        const std::uint8_t* texel = image->m_texels.data();
        for (std::size_t at = 0; at < density.size(); at += 3, texel += CHANNELS) {
            density[at] += scaled[texel[0]];
            density[at + 1] += scaled[texel[1]];
            density[at + 2] += scaled[texel[2]];
        }
        while (m_decoded.size() > std::max(KEPT_IMAGES, shares.size())) {
            m_decoded.erase(
                std::ranges::min_element(m_decoded, {}, [](const auto& entry) { return entry.second.m_lastUse; }));
        }
    }
    if (density.empty()) {
        JUNK_LOG_ERROR(TAG, "mixSkinFailed: reason=noShares");
        return std::nullopt;
    }
    result.m_texels.resize(density.size() / 3 * CHANNELS);
    std::uint8_t* out = result.m_texels.data();
    for (std::size_t at = 0; at < density.size(); at += 3, out += CHANNELS) {
        out[0] = table.m_level[static_cast<std::size_t>(density[at] + 0.5f)];
        out[1] = table.m_level[static_cast<std::size_t>(density[at + 1] + 0.5f)];
        out[2] = table.m_level[static_cast<std::size_t>(density[at + 2] + 0.5f)];
        out[3] = 255;
    }
    return result;
}

void drawHairMarks(ColourImage& image, std::span<const HairMark> marks, std::array<std::uint8_t, 3> colour) {
    const float width = static_cast<float>(image.m_width);
    const float height = static_cast<float>(image.m_height);
    for (const HairMark& mark : marks) {
        const Junk::Core::Vec2 along{mark.m_along.x * width, mark.m_along.y * height};
        const int steps = std::max(static_cast<int>(std::ceil(std::hypot(along.x, along.y) * 1.5f)), 1);
        for (int step = 0; step <= steps; ++step) {
            const float t = static_cast<float>(step) / static_cast<float>(steps);
            const float x = mark.m_root.x * width + along.x * t - 0.5f;
            const float y = mark.m_root.y * height + along.y * t - 0.5f;
            const float left = std::floor(x);
            const float top = std::floor(y);
            for (int corner = 0; corner < 4; ++corner) {
                const float atX = left + static_cast<float>(corner & 1);
                const float atY = top + static_cast<float>(corner >> 1);
                if (atX < 0.0f || atY < 0.0f || atX >= width || atY >= height) {
                    continue;
                }
                const float cover = (1.0f - std::abs(x - atX)) * (1.0f - std::abs(y - atY)) * mark.m_strength;
                std::uint8_t* texel =
                    image.m_texels.data() +
                    (static_cast<std::size_t>(atY) * image.m_width + static_cast<std::size_t>(atX)) * CHANNELS;
                for (std::size_t channel = 0; channel < colour.size(); ++channel) {
                    const float from = static_cast<float>(texel[channel]);
                    const float to = std::min(static_cast<float>(colour[channel]), from);
                    texel[channel] = static_cast<std::uint8_t>(from + (to - from) * std::clamp(cover, 0.0f, 1.0f));
                }
            }
        }
    }
}

}  // namespace MakersDozen::Creator
