#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Canvas.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/SurfaceLooks.h"
#include "MakersDozen/Creator/SurfaceMapsInterface.h"
#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Creator {

/// Lays surfaces out in textures as other programs know them, from what the character's own shaders draw them with,
/// and brings them back to the host as pictures, one after another.
class SurfaceUnwrap final {
public:
    /// What a picture tells about a surface.
    enum class Sheet : std::uint8_t {
        COLOURS,
        /// Normals in tangent space, green pointing up in the picture.
        NORMALS,
        /// Red: how much of its surroundings a place sees. Green: roughness. Blue: metalness.
        FINISH,
    };

    explicit SurfaceUnwrap(Junk::Rhi::RenderDeviceInterface& device);

    /// Orders the `sheet` of skin from the textures of `SkinUnwrap.slang`: `maps`, and then `last`, which must stay
    /// valid until it is done. The picture is as large as `maps` have it, but at most `most` texels wide and high.
    /// Returns its place among the pictures.
    std::size_t addSkin(
        std::string name,
        Sheet sheet,
        const SkinLook& look,
        std::shared_ptr<SurfaceMapsInterface> maps,
        Junk::Rhi::TextureViewHandle last,
        std::uint32_t most);

    /// The same for a garment and the textures of `ClothUnwrap.slang`.
    std::size_t addCloth(
        std::string name,
        Sheet sheet,
        const ClothLook& look,
        std::shared_ptr<SurfaceMapsInterface> maps,
        std::uint32_t most);

    /// The same for an eye, which has no textures and is `side` texels wide and high.
    std::size_t addEye(std::string name, Sheet sheet, const EyeLook& look, std::uint32_t side);

    /// Goes on for a moment, but does not wait for the device. Returns whether something is left to do.
    bool step();

    [[nodiscard]] float progress() const noexcept;

    /// The pictures, in the order they were added; empty, after the reason was logged, when one could not be had.
    /// Precondition: `step` has returned `false`.
    [[nodiscard]] std::vector<Export::Image> pictures();

private:
    enum class Kind : std::uint8_t {
        SKIN,
        CLOTH,
        EYE,
    };

    struct Order {
        std::string m_name{};
        Kind m_kind = Kind::SKIN;
        Sheet m_sheet = Sheet::COLOURS;
        std::vector<std::byte> m_uniforms{};
        /// The textures, those in `m_maps` first, if there are any. They are let go of when the picture is there.
        std::shared_ptr<SurfaceMapsInterface> m_maps{};
        std::vector<Junk::Rhi::TextureViewHandle> m_last{};
        std::uint32_t m_most = 0;
    };

    template <typename Look>
    std::size_t add(Order order, const Look& look);
    [[nodiscard]] const CanvasBrush* brushFor(const Order& order);
    /// Paints `order` and asks for its texels. Returns whether that worked.
    bool paint(const Order& order);

    Junk::Rhi::RenderDeviceInterface& m_device;
    /// By kind, and whether they paint colours.
    std::map<std::pair<Kind, bool>, std::unique_ptr<CanvasBrush>> m_brushes;
    std::vector<Order> m_orders;
    std::vector<Export::Image> m_pictures;
    std::unique_ptr<Canvas> m_canvas;
    /// Where the texels of `m_canvas` arrive, as a picture.
    std::shared_ptr<std::optional<Export::Image>> m_arriving;
    bool m_hasFailed = false;
};

}  // namespace MakersDozen::Creator
