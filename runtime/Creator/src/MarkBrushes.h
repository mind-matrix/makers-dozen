#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Canvas.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/SkinCharts.h"
#include "MakersDozen/Creator/SkinPaint.h"

namespace MakersDozen::Creator {

/// What paints tattoos and scars into a skin that `SkinCanvas.slang` painted, on the charts it lies flat on. Outlives
/// the canvases painted with it.
class MarkBrushes final {
public:
    /// A picture on the device, and its width over its height.
    struct Picture {
        Junk::Rhi::TextureViewHandle m_view{};
        float m_shape = 1.0f;
    };
    /// The picture of a print, nothing when it has not arrived.
    using PictureOf = std::function<std::optional<Picture>(const Print&)>;

    /// Prepares the marks for skins of `format`. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<MarkBrushes> create(
        Junk::Rhi::RenderDeviceInterface& device,
        std::unique_ptr<SkinCharts> charts,
        Junk::Rhi::TextureFormat format);

    ~MarkBrushes();
    MarkBrushes(const MarkBrushes&) = delete;
    MarkBrushes& operator=(const MarkBrushes&) = delete;

    /// The marks of `recipe`, the lowest first, on a skin that is painted with `skin` from `sources` and whose surface
    /// has its points at `points`.
    [[nodiscard]] std::vector<CanvasPrint> prints(
        const CharacterRecipe& recipe,
        std::span<const Junk::Core::Vec3> points,
        const SkinPaint& skin,
        std::span<const Junk::Rhi::TextureViewHandle> sources,
        const PictureOf& pictureOf) const;

private:
    MarkBrushes(Junk::Rhi::RenderDeviceInterface& device, std::unique_ptr<SkinCharts> charts);
    bool upload(Junk::Rhi::BufferHandle& buffer, std::span<const std::byte> bytes, Junk::Rhi::BufferUsage usage);

    Junk::Rhi::RenderDeviceInterface& m_device;
    std::unique_ptr<SkinCharts> m_charts;
    std::unique_ptr<CanvasBrush> m_tattoo;
    std::unique_ptr<CanvasBrush> m_scar;
    Junk::Rhi::BufferHandle m_points{};
    Junk::Rhi::BufferHandle m_corners{};
};

}  // namespace MakersDozen::Creator
