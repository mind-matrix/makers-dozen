#include "SurfaceUnwrap.h"

#include <algorithm>
#include <string_view>

#include "Junk/Core/Log.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Rhi/Formats.h"
#include "Junk/Rhi/Sampler.h"
#include "Junk/Shaders/ClothUnwrap.h"
#include "Junk/Shaders/EyeUnwrap.h"
#include "Junk/Shaders/SkinUnwrap.h"
#include "MakersDozen/Export/ImageFile.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;

constexpr std::string_view TAG = "Creator";
constexpr int COLOUR_QUALITY = 95;
constexpr int VALUE_QUALITY = 98;

/// The uniforms of the unwrapping shaders.
template <typename Look>
struct Unwrap {
    Look m_look{};
    /// x: the `Sheet`, as the shader of the surface counts them.
    Junk::Core::Vec4 m_choice{};
};

std::span<const std::byte> packageOf(bool isSkin, bool isCloth) {
    if (isSkin) {
        return Junk::Shaders::SkinUnwrap::package();
    }
    return isCloth ? Junk::Shaders::ClothUnwrap::package() : Junk::Shaders::EyeUnwrap::package();
}

}  // namespace

SurfaceUnwrap::SurfaceUnwrap(Rhi::RenderDeviceInterface& device) : m_device(device) {
}

template <typename Look>
std::size_t SurfaceUnwrap::add(Order order, const Look& look) {
    const Unwrap<Look> uniforms{.m_look = look, .m_choice = {static_cast<float>(order.m_sheet), 0.0f, 0.0f, 0.0f}};
    const std::span<const std::byte> bytes = std::as_bytes(std::span(&uniforms, 1));
    order.m_uniforms.assign(bytes.begin(), bytes.end());
    m_orders.push_back(std::move(order));
    return m_orders.size() - 1;
}

std::size_t SurfaceUnwrap::addSkin(
    std::string name,
    Sheet sheet,
    const SkinLook& look,
    std::shared_ptr<SurfaceMapsInterface> maps,
    Rhi::TextureViewHandle last,
    std::uint32_t most) {
    return add(
        {.m_name = std::move(name),
         .m_kind = Kind::SKIN,
         .m_sheet = sheet,
         .m_maps = std::move(maps),
         .m_last = {last},
         .m_most = most},
        look);
}

std::size_t SurfaceUnwrap::addCloth(
    std::string name,
    Sheet sheet,
    const ClothLook& look,
    std::shared_ptr<SurfaceMapsInterface> maps,
    std::uint32_t most) {
    return add(
        {.m_name = std::move(name), .m_kind = Kind::CLOTH, .m_sheet = sheet, .m_maps = std::move(maps), .m_most = most},
        look);
}

std::size_t SurfaceUnwrap::addEye(std::string name, Sheet sheet, const EyeLook& look, std::uint32_t side) {
    return add({.m_name = std::move(name), .m_kind = Kind::EYE, .m_sheet = sheet, .m_most = side}, look);
}

const CanvasBrush* SurfaceUnwrap::brushFor(const Order& order) {
    const bool isColour = order.m_sheet == Sheet::COLOURS;
    std::unique_ptr<CanvasBrush>& brush = m_brushes[{order.m_kind, isColour}];
    if (brush == nullptr) {
        brush = CanvasBrush::create(
            m_device,
            "unwrap",
            packageOf(order.m_kind == Kind::SKIN, order.m_kind == Kind::CLOTH),
            isColour ? Rhi::TextureFormat::RGBA8_UNORM_SRGB : Rhi::TextureFormat::RGBA8_UNORM,
            {.m_beyond = Rhi::AddressMode::REPEAT});
    }
    return brush.get();
}

bool SurfaceUnwrap::paint(const Order& order) {
    const CanvasBrush* const brush = brushFor(order);
    const std::uint32_t side = order.m_maps != nullptr ? std::min(order.m_maps->side(), order.m_most) : order.m_most;
    std::vector<Rhi::TextureViewHandle> maps;
    if (order.m_maps != nullptr) {
        maps = order.m_maps->views();
        if (maps.empty()) {
            return false;
        }
    }
    maps.insert(maps.end(), order.m_last.begin(), order.m_last.end());
    m_canvas =
        brush == nullptr
            ? nullptr
            : Canvas::create(*brush, order.m_name, side, side, order.m_uniforms.size(), Canvas::Purpose::READING);
    if (m_canvas == nullptr || !m_canvas->paint(order.m_uniforms, maps)) {
        return false;
    }
    m_arriving = std::make_shared<std::optional<Export::Image>>();
    const int quality = order.m_sheet == Sheet::COLOURS ? COLOUR_QUALITY : VALUE_QUALITY;
    return m_canvas->read([arriving = m_arriving, name = order.m_name, quality](const Rhi::TextureReadResult& read) {
        if (!read) {
            JUNK_LOG_ERROR(TAG, "unwrapFailed: reason=read, name=", name);
            *arriving = Export::Image{};
            return;
        }
        const Rhi::ReadTexels& texels = read.value();
        *arriving = Export::jpegOf(
            name,
            {.m_width = texels.m_size.m_width,
             .m_height = texels.m_size.m_height,
             .m_bytesPerRow = texels.m_bytesPerRow,
             .m_bytes = texels.m_texels},
            quality);
    });
}

bool SurfaceUnwrap::step() {
    if (m_arriving != nullptr) {
        if (!m_arriving->has_value()) {
            return true;
        }
        m_hasFailed = m_hasFailed || m_arriving->value().m_file.empty();
        m_orders[m_pictures.size()].m_maps = nullptr;
        m_pictures.push_back(std::move(m_arriving->value()));
        m_arriving = nullptr;
        m_canvas = nullptr;
    }
    if (m_hasFailed || m_pictures.size() == m_orders.size()) {
        return false;
    }
    const Order& order = m_orders[m_pictures.size()];
    if (order.m_maps != nullptr && order.m_maps->step()) {
        return true;
    }
    m_hasFailed = !paint(order);
    return !m_hasFailed;
}

float SurfaceUnwrap::progress() const noexcept {
    return m_orders.empty() ? 1.0f : static_cast<float>(m_pictures.size()) / static_cast<float>(m_orders.size());
}

std::vector<Export::Image> SurfaceUnwrap::pictures() {
    return m_hasFailed ? std::vector<Export::Image>{} : std::move(m_pictures);
}

}  // namespace MakersDozen::Creator
