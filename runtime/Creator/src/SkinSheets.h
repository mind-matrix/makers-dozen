/// \file
/// The textures that a character's skin is drawn with, which the device paints from pictures all characters share.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>

#include "Canvas.h"
#include "GpuResources.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/SkinPaint.h"
#include "MakersDozen/Creator/VeinNetwork.h"

namespace MakersDozen::Creator {

/// The pictures that skin is painted from.
enum class SkinPicture : std::uint8_t {
    TONES,
    DETAIL,
    MARKS,
    REGIONS,
    GRAIN,
    BODY_LINES,
    HEAD_LINES,
    BODY_ZONES,
    HEAD_ZONES,
    BODY_FINISH,
    HEAD_FINISH,
    BODY_PLACES,
    HEAD_PLACES,
    CLOUDS,
    MUSCLES,
    FIRST_VEINS,
    SECOND_VEINS,
    /// The slopes of the crinkles of `GRAIN`, which are made from it and have no file.
    CRINKLES,
    COUNT,
};

inline constexpr std::size_t SKIN_FILES = static_cast<std::size_t>(SkinPicture::CRINKLES);

/// Their files, in their order.
inline constexpr std::array<std::string_view, SKIN_FILES> SKIN_PICTURES{
    "skins/tones.png",
    "skins/detail.jpg",
    "skins/marks.png",
    "skins/regions.png",
    "skin_grain.jpg",
    "skin_lines.png",
    "face_lines.png",
    "skin_zones.png",
    "face_zones.png",
    "skin_finish.png",
    "face_finish.png",
    "skin_places.png",
    "face_places.png",
    "skin_clouds.png",
    "skin_muscles.png",
    "skin_veins_0.png",
    "skin_veins_1.png"};

/// What the texels of `picture` are, and which mip levels its texture needs.
[[nodiscard]] GpuTexture::Kind kindOf(SkinPicture picture) noexcept;
[[nodiscard]] GpuTexture::Levels levelsOf(SkinPicture picture) noexcept;

/// The pictures on the device, in their order.
using SkinPictures = std::array<Junk::Rhi::TextureViewHandle, static_cast<std::size_t>(SkinPicture::COUNT)>;

/// The textures skin is drawn with, in the order in which they can be painted: later ones are painted from earlier
/// ones.
enum class SkinSheet : std::uint8_t {
    VEINS,
    BODY_COLOURS,
    HEAD_COLOURS,
    HEAD_RELIEF,
    BODY_RELIEF,
    COUNT,
};

/// The sides of the textures in texels, in the order of `SkinSheet`.
using SkinSides = std::array<std::uint32_t, static_cast<std::size_t>(SkinSheet::COUNT)>;

/// What a character's skin is painted from.
struct SkinPaints {
    VeinPaint m_veins{};
    SkinPaint m_body{};
    SkinPaint m_head{};
};

/// The colours of skin, which `SkinCanvas.slang` and the shaders of marks paint.
inline constexpr Junk::Rhi::TextureFormat SKIN_FORMAT = Junk::Rhi::TextureFormat::RGBA8_UNORM_SRGB;

/// The slopes of the skin's grain on the head, when `isHead` says so, or on the body, as `skinGrain` in
/// `SkinSurface.slang` wants them. The picture `SkinPicture::GRAIN` holds the `heights`.
[[nodiscard]] ColourImage grainSlopes(const ColourImage& heights, bool isHead);

/// The shaders that paint skin. Outlive the sheets painted with them.
class SkinBrushes final {
public:
    /// Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<SkinBrushes> create(Junk::Rhi::RenderDeviceInterface& device);

private:
    friend class SkinSheets;

    SkinBrushes() = default;

    std::unique_ptr<CanvasBrush> m_veins;
    std::unique_ptr<CanvasBrush> m_colours;
    std::unique_ptr<CanvasBrush> m_relief;
};

/// The textures of one character's skin. Released with their owner.
class SkinSheets final {
public:
    using Views = std::array<Junk::Rhi::TextureViewHandle, static_cast<std::size_t>(SkinSheet::COUNT)>;

    /// Creates textures of `sides` for what `shown` does not have. What it has must outlive the sheets and is never
    /// painted. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<SkinSheets>
    create(const SkinBrushes& brushes, const SkinSides& sides, const Views& shown = {});

    /// Paints `sheet` from `paints`, `pictures` and the sheets before it, and then `prints` over it. Returns `false`,
    /// after logging the reason, when the device fails.
    bool paint(
        SkinSheet sheet,
        const SkinPaints& paints,
        const SkinPictures& pictures,
        std::span<const CanvasPrint> prints = {});

    /// Whether `sheet` is painted here and not shown from elsewhere.
    [[nodiscard]] bool paints(SkinSheet sheet) const noexcept;
    [[nodiscard]] Junk::Rhi::TextureViewHandle view(SkinSheet sheet) const noexcept;
    [[nodiscard]] const Views& views() const noexcept;

    /// What the colours of the head or of the body are painted from, in the order in which `SkinTone.slang` binds it.
    [[nodiscard]] static std::array<Junk::Rhi::TextureViewHandle, 10> colourSources(
        const SkinPictures& pictures,
        bool isHead) noexcept;

private:
    SkinSheets() = default;

    std::array<std::unique_ptr<Canvas>, static_cast<std::size_t>(SkinSheet::COUNT)> m_canvases;
    Views m_views{};
};

}  // namespace MakersDozen::Creator
