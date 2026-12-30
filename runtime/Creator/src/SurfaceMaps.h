/// \file
/// The textures of skin and clothes in the full size of the pictures they are made from.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Canvas.h"
#include "GpuResources.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/SurfaceMapsInterface.h"
#include "SkinSheets.h"

namespace MakersDozen::Creator {

/// The sides of the textures that skin, and clothes that are painted after a design, are laid out from, in texels.
inline constexpr std::uint32_t FULL_SKIN_TEXELS = 2048;
inline constexpr std::uint32_t FULL_CLOTH_TEXELS = 2048;
/// The side of the largest pictures that clothes are made from, in texels.
inline constexpr std::uint32_t FULL_PICTURE_TEXELS = 1024;

/// What a design is painted on (`cutTexture` of `ClothCanvas.slang`): the `zones` of a garment with its light and dark,
/// `shade`, in the alpha. Returns `std::nullopt`, after logging the reason, when the two differ in size.
[[nodiscard]] std::optional<ColourImage> cutImage(ColourImage zones, const ColourImage& shade);

/// The `normals` of a surface with how rough it is and how much of it is metal, the green and blue of `finish`, in blue
/// and alpha. Returns `std::nullopt`, after logging the reason, when the two differ in size.
[[nodiscard]] std::optional<ColourImage> detailImage(ColourImage normals, const ColourImage& finish);

/// Textures that are there already. Their owner must outlive them.
class ShownMaps final : public SurfaceMapsInterface {
public:
    ShownMaps(std::vector<Junk::Rhi::TextureViewHandle> views, std::uint32_t side);

    bool step() override;
    [[nodiscard]] std::vector<Junk::Rhi::TextureViewHandle> views() const override;
    [[nodiscard]] std::uint32_t side() const noexcept override;

private:
    std::vector<Junk::Rhi::TextureViewHandle> m_views;
    std::uint32_t m_side;
};

/// The textures of skin, painted in full where a character has them smaller.
class SkinMaps final : public SurfaceMapsInterface {
public:
    /// The files of the pictures that a character may have smaller than they are, the first of `SKIN_PICTURES`; empty
    /// for those it has in full.
    static constexpr std::size_t FILES = 4;
    using Files = std::array<std::vector<std::byte>, FILES>;

    struct Order {
        /// Outlives the maps.
        const SkinBrushes* m_brushes = nullptr;
        SkinPaints m_paints{};
        /// The pictures and the textures as the character has them, the latter only where they are full. Their owner
        /// outlives the maps.
        SkinPictures m_pictures{};
        SkinSheets::Views m_shown{};
        Files m_files{};
        /// The marks on skin of the head, when `isHead` says so, or of the body, painted from `pictures`.
        std::function<std::vector<CanvasPrint>(const SkinPictures& pictures, bool isHead)> m_marks{};
        /// The slopes of the grain, and what `SkinUnwrap.slang` binds after them and before the veins.
        std::vector<Junk::Rhi::TextureViewHandle> m_others{};
    };

    SkinMaps(Junk::Rhi::RenderDeviceInterface& device, Order order);

    bool step() override;
    [[nodiscard]] std::vector<Junk::Rhi::TextureViewHandle> views() const override;
    [[nodiscard]] std::uint32_t side() const noexcept override;

private:
    /// Reads the file `index`, if there is one. Returns whether that worked.
    bool read(std::size_t index);
    bool paint(SkinSheet sheet);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Order m_order;
    std::array<std::unique_ptr<GpuTexture>, FILES> m_sources;
    std::unique_ptr<SkinSheets> m_sheets;
    std::size_t m_done = 0;
    bool m_hasFailed = false;
};

/// The textures of `SkinUnwrap.slang` in their order but for the last: `sheets` and, between those of the skin and the
/// veins, `others`.
[[nodiscard]] std::vector<Junk::Rhi::TextureViewHandle> skinMapViews(
    const SkinSheets::Views& sheets,
    std::span<const Junk::Rhi::TextureViewHandle> others);

/// The textures of a garment: its colours, its normals and the weave of its fabric.
class ClothMaps final : public SurfaceMapsInterface {
public:
    /// A texture, and the file it is made from anew when there is one.
    struct Source {
        Junk::Rhi::TextureViewHandle m_shown{};
        std::vector<std::byte> m_file{};
    };

    /// A design that the colours of a garment are painted after.
    struct Design {
        /// Paints clothes (`ClothCanvas.slang`). Outlives the maps.
        const CanvasBrush* m_brush = nullptr;
        std::vector<std::byte> m_paint{};
        /// `cutTexture`, whose file has the zones, and the file of its light and dark.
        Source m_cut{};
        std::vector<std::byte> m_shade{};
        Junk::Rhi::TextureViewHandle m_panels{};
        /// The pictures on it, given `m_cut` and `m_panels`.
        std::function<std::vector<CanvasPrint>(std::span<const Junk::Rhi::TextureViewHandle>)> m_prints{};
    };

    struct Order {
        /// What it is painted after, or nothing for `m_colours`.
        std::optional<Design> m_design{};
        Source m_colours{};
        Source m_normals{};
        /// The file of the finish that goes with the file of the normals, as in `detailImage`; empty for none.
        std::vector<std::byte> m_finish{};
        Junk::Rhi::TextureViewHandle m_weave{};
    };

    ClothMaps(Junk::Rhi::RenderDeviceInterface& device, Order order);

    bool step() override;
    [[nodiscard]] std::vector<Junk::Rhi::TextureViewHandle> views() const override;
    [[nodiscard]] std::uint32_t side() const noexcept override;

private:
    /// Reads `source`, if it has a file, into `texture`. Returns whether that worked.
    bool read(Source& source, GpuTexture::Kind kind, std::unique_ptr<GpuTexture>& texture);
    bool readNormals();
    bool readCut(Design& design, std::unique_ptr<GpuTexture>& texture);
    bool paint(const Design& design);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Order m_order;
    std::unique_ptr<GpuTexture> m_colours;
    std::unique_ptr<GpuTexture> m_normals;
    std::unique_ptr<GpuTexture> m_cut;
    std::unique_ptr<Canvas> m_canvas;
    std::size_t m_done = 0;
    bool m_hasFailed = false;
};

}  // namespace MakersDozen::Creator
