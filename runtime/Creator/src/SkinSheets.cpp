#include "SkinSheets.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Shaders/SkinCanvas.h"
#include "Junk/Shaders/SkinRelief.h"
#include "Junk/Shaders/VeinCanvas.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, static_cast<std::size_t>(SkinSheet::COUNT)> LABELS{
    "veins",
    "bodyColours",
    "headColours",
    "headRelief",
    "bodyRelief"};

/// What the channels of `skin_grain.jpg` hold.
enum class Grain : std::uint8_t {
    PITS,
    FURROWS,
    CRINKLES,
};

/// How many steps of a slope there are to a step of height from one texel to the next but one, by `Grain`.
constexpr std::array GRAIN_GAINS{2.4f, 3.2f, 2.4f};
constexpr int LEVEL_SLOPE = 128;
constexpr int STEEPEST = 127;

bool isOfHead(SkinSheet sheet) {
    return sheet == SkinSheet::HEAD_COLOURS || sheet == SkinSheet::HEAD_RELIEF;
}

/// The height that a tile of the grain has at a texel, which may be one past its edge. Crinkles run along the rows of
/// their tile and around a limb, whose length lies along the rows of the skin, so they are turned.
float heightOf(const ColourImage& heights, std::uint32_t column, std::uint32_t row, Grain grain) {
    if (grain == Grain::CRINKLES) {
        std::swap(column, row);
    }
    const std::size_t texel =
        std::size_t{row % heights.m_height} * heights.m_width + std::size_t{column % heights.m_width};
    return static_cast<float>(heights.m_texels[texel * 4 + static_cast<std::size_t>(grain)]);
}

std::size_t sizeOf(SkinSheet sheet) {
    return sheet == SkinSheet::VEINS ? sizeof(VeinPaint) : sizeof(SkinPaint);
}

}  // namespace

GpuTexture::Kind kindOf(SkinPicture picture) noexcept {
    switch (picture) {
        case SkinPicture::TONES:
            return GpuTexture::Kind::COLOUR;
        case SkinPicture::MARKS:
            return GpuTexture::Kind::PAIRS;
        case SkinPicture::DETAIL:
        case SkinPicture::REGIONS:
        case SkinPicture::GRAIN:
        case SkinPicture::BODY_LINES:
        case SkinPicture::HEAD_LINES:
        case SkinPicture::BODY_ZONES:
        case SkinPicture::HEAD_ZONES:
        case SkinPicture::BODY_FINISH:
        case SkinPicture::HEAD_FINISH:
        case SkinPicture::BODY_PLACES:
        case SkinPicture::HEAD_PLACES:
        case SkinPicture::CLOUDS:
        case SkinPicture::CRINKLES:
        case SkinPicture::MUSCLES:
        case SkinPicture::FIRST_VEINS:
        case SkinPicture::SECOND_VEINS:
        case SkinPicture::COUNT:
            break;
    }
    return GpuTexture::Kind::VALUES;
}

GpuTexture::Levels levelsOf(SkinPicture picture) noexcept {
    return picture == SkinPicture::GRAIN || picture == SkinPicture::MUSCLES ? GpuTexture::Levels::ALL
                                                                            : GpuTexture::Levels::FIRST;
}

ColourImage grainSlopes(const ColourImage& heights, bool isHead) {
    ColourImage slopes{.m_width = heights.m_width, .m_height = heights.m_height, .m_texels = heights.m_texels};
    const auto heightAt = [&](std::uint32_t column, std::uint32_t row, Grain grain) {
        return heightOf(heights, column, row, grain);
    };
    const auto encoded = [](float slope) {
        return static_cast<std::uint8_t>(
            LEVEL_SLOPE + std::clamp(static_cast<int>(std::lround(slope)), -STEEPEST, STEEPEST));
    };
    const std::array grains{isHead ? Grain::PITS : Grain::CRINKLES, Grain::FURROWS};
    for (std::uint32_t row = 0; row < heights.m_height; ++row) {
        for (std::uint32_t column = 0; column < heights.m_width; ++column) {
            const std::size_t texel = (std::size_t{row} * heights.m_width + column) * 4;
            for (std::size_t part = 0; part < grains.size(); ++part) {
                const Grain grain = grains[part];
                const float gain = GRAIN_GAINS[static_cast<std::size_t>(grain)];
                slopes.m_texels[texel + part * 2] = encoded(
                    gain * (heightAt(column + 1, row, grain) - heightAt(column + heights.m_width - 1, row, grain)));
                slopes.m_texels[texel + part * 2 + 1] = encoded(
                    gain * (heightAt(column, row + 1, grain) - heightAt(column, row + heights.m_height - 1, grain)));
            }
        }
    }
    return slopes;
}

std::unique_ptr<SkinBrushes> SkinBrushes::create(Rhi::RenderDeviceInterface& device) {
    constexpr auto VALUES = Rhi::TextureFormat::RGBA8_UNORM;
    const BrushStroke tiled{.m_beyond = Rhi::AddressMode::REPEAT};
    std::unique_ptr<SkinBrushes> brushes(new SkinBrushes());
    brushes->m_veins = CanvasBrush::create(device, "veins", Junk::Shaders::VeinCanvas::package(), VALUES);
    brushes->m_colours =
        CanvasBrush::create(device, "skinColours", Junk::Shaders::SkinCanvas::package(), SKIN_FORMAT, tiled);
    brushes->m_relief = CanvasBrush::create(device, "skinRelief", Junk::Shaders::SkinRelief::package(), VALUES, tiled);
    const bool isWhole = brushes->m_veins != nullptr && brushes->m_colours != nullptr && brushes->m_relief != nullptr;
    return isWhole ? std::move(brushes) : nullptr;
}

std::unique_ptr<SkinSheets> SkinSheets::create(const SkinBrushes& brushes, const SkinSides& sides, const Views& shown) {
    std::unique_ptr<SkinSheets> sheets(new SkinSheets());
    sheets->m_views = shown;
    for (std::size_t index = 0; index < sides.size(); ++index) {
        if (!shown[index].isNull()) {
            continue;
        }
        const auto sheet = static_cast<SkinSheet>(index);
        const bool isColour = sheet == SkinSheet::BODY_COLOURS || sheet == SkinSheet::HEAD_COLOURS;
        const CanvasBrush& brush =
            sheet == SkinSheet::VEINS ? *brushes.m_veins : *(isColour ? brushes.m_colours : brushes.m_relief);
        sheets->m_canvases[index] = Canvas::create(brush, LABELS[index], sides[index], sides[index], sizeOf(sheet));
        if (sheets->m_canvases[index] == nullptr) {
            return nullptr;
        }
        sheets->m_views[index] = sheets->m_canvases[index]->view();
    }
    return sheets;
}

std::array<Rhi::TextureViewHandle, 10> SkinSheets::colourSources(const SkinPictures& pictures, bool isHead) noexcept {
    const auto of = [&](SkinPicture picture) { return pictures[static_cast<std::size_t>(picture)]; };
    return {
        of(SkinPicture::TONES),
        of(SkinPicture::DETAIL),
        of(SkinPicture::MARKS),
        of(SkinPicture::REGIONS),
        of(SkinPicture::GRAIN),
        of(isHead ? SkinPicture::HEAD_LINES : SkinPicture::BODY_LINES),
        of(isHead ? SkinPicture::HEAD_ZONES : SkinPicture::BODY_ZONES),
        of(isHead ? SkinPicture::HEAD_FINISH : SkinPicture::BODY_FINISH),
        of(isHead ? SkinPicture::HEAD_PLACES : SkinPicture::BODY_PLACES),
        of(SkinPicture::CLOUDS)};
}

bool SkinSheets::paint(
    SkinSheet sheet,
    const SkinPaints& paints,
    const SkinPictures& pictures,
    std::span<const CanvasPrint> prints) {
    Canvas* const canvas = m_canvases[static_cast<std::size_t>(sheet)].get();
    if (canvas == nullptr) {
        JUNK_LOG_ERROR(TAG, "paintSkinFailed: reason=shown, sheet=", LABELS[static_cast<std::size_t>(sheet)]);
        return false;
    }
    const auto of = [&](SkinPicture picture) { return pictures[static_cast<std::size_t>(picture)]; };
    if (sheet == SkinSheet::VEINS) {
        const std::array sources{of(SkinPicture::FIRST_VEINS), of(SkinPicture::SECOND_VEINS)};
        return canvas->paint(std::as_bytes(std::span(&paints.m_veins, 1)), sources, prints);
    }
    const bool isHead = isOfHead(sheet);
    const std::span<const std::byte> paint = std::as_bytes(std::span(isHead ? &paints.m_head : &paints.m_body, 1));
    if (sheet == SkinSheet::BODY_COLOURS || sheet == SkinSheet::HEAD_COLOURS) {
        return canvas->paint(paint, colourSources(pictures, isHead), prints);
    }
    const std::array sources{
        view(isHead ? SkinSheet::HEAD_COLOURS : SkinSheet::BODY_COLOURS),
        of(SkinPicture::CRINKLES),
        of(isHead ? SkinPicture::HEAD_LINES : SkinPicture::BODY_LINES),
        of(isHead ? SkinPicture::HEAD_ZONES : SkinPicture::BODY_ZONES),
        of(isHead ? SkinPicture::HEAD_FINISH : SkinPicture::BODY_FINISH),
        of(SkinPicture::MUSCLES),
        view(SkinSheet::VEINS),
        of(isHead ? SkinPicture::HEAD_PLACES : SkinPicture::BODY_PLACES),
        of(SkinPicture::CLOUDS)};
    return canvas->paint(paint, sources, prints);
}

bool SkinSheets::paints(SkinSheet sheet) const noexcept {
    return m_canvases[static_cast<std::size_t>(sheet)] != nullptr;
}

Rhi::TextureViewHandle SkinSheets::view(SkinSheet sheet) const noexcept {
    return m_views[static_cast<std::size_t>(sheet)];
}

const SkinSheets::Views& SkinSheets::views() const noexcept {
    return m_views;
}

}  // namespace MakersDozen::Creator
