#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Canvas.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/SurfaceLooks.h"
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
        /// Red: how much of its surroundings a place sees. Green: roughness.
        FINISH,
    };

    explicit SurfaceUnwrap(Junk::Rhi::RenderDeviceInterface& device);

    /// Orders the `sheet` of skin, `side` texels wide and high, from the textures of `SkinUnwrap.slang`. All views must
    /// stay valid until it is done. Returns its place among the pictures.
    std::size_t addSkin(
        std::string name,
        Sheet sheet,
        const SkinLook& look,
        std::span<const Junk::Rhi::TextureViewHandle> maps,
        std::uint32_t side);

    /// The same for a garment and the textures of `ClothUnwrap.slang`.
    std::size_t addCloth(
        std::string name,
        Sheet sheet,
        const ClothLook& look,
        std::span<const Junk::Rhi::TextureViewHandle> maps,
        std::uint32_t side);

    /// The same for an eye, which has no textures.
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
        std::vector<Junk::Rhi::TextureViewHandle> m_maps{};
        std::uint32_t m_side = 0;
    };

    template <typename Look>
    std::size_t add(
        std::string name,
        Kind kind,
        Sheet sheet,
        const Look& look,
        std::span<const Junk::Rhi::TextureViewHandle> maps,
        std::uint32_t side);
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
