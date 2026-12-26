#include "SurfaceMaps.h"

#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace Rhi = Junk::Rhi;

namespace {

constexpr std::string_view TAG = "Creator";

}  // namespace

std::optional<ColourImage> cutImage(ColourImage zones, const ColourImage& shade) {
    if (zones.m_texels.size() != shade.m_texels.size()) {
        JUNK_LOG_ERROR(TAG, "cutOutFailed: reason=size");
        return std::nullopt;
    }
    for (std::size_t at = 0; at + 3 < zones.m_texels.size(); at += 4) {
        zones.m_texels[at + 3] = shade.m_texels[at];
    }
    return zones;
}

std::optional<ColourImage> detailImage(ColourImage normals, const ColourImage& finish) {
    if (normals.m_texels.size() != finish.m_texels.size() || normals.m_width != finish.m_width) {
        JUNK_LOG_ERROR(TAG, "detailImageFailed: reason=size");
        return std::nullopt;
    }
    for (std::size_t at = 0; at + 3 < normals.m_texels.size(); at += 4) {
        normals.m_texels[at + 2] = finish.m_texels[at + 1];
        normals.m_texels[at + 3] = finish.m_texels[at + 2];
    }
    return normals;
}

ShownMaps::ShownMaps(std::vector<Rhi::TextureViewHandle> views, std::uint32_t side) :
        m_views(std::move(views)), m_side(side) {
}

bool ShownMaps::step() {
    return false;
}

std::vector<Rhi::TextureViewHandle> ShownMaps::views() const {
    return m_views;
}

std::uint32_t ShownMaps::side() const noexcept {
    return m_side;
}

SkinMaps::SkinMaps(Rhi::RenderDeviceInterface& device, Order order) : m_device(device), m_order(std::move(order)) {
}

bool SkinMaps::step() {
    if (m_isDone) {
        return false;
    }
    if (m_read < m_sources.size()) {
        const std::size_t index = m_read++;
        const bool isColour = index == 0;
        const std::optional<ColourImage> image =
            decodeImage(std::exchange(m_order.m_files[index], {}), FULL_SKIN_TEXELS, isColour);
        m_sources[index] = image.has_value() ? GpuTexture::create(
                                                   m_device,
                                                   "skinSource",
                                                   *image,
                                                   isColour ? GpuTexture::Kind::COLOUR : GpuTexture::Kind::VALUES,
                                                   GpuTexture::Levels::FIRST)
                                             : nullptr;
        m_isDone = m_sources[index] == nullptr;
        return !m_isDone;
    }
    if (!paint()) {
        m_canvas = nullptr;
    }
    m_sources = {};
    m_isDone = true;
    return false;
}

bool SkinMaps::paint() {
    std::array<Rhi::TextureViewHandle, std::tuple_size_v<Files>> sources{};
    for (std::size_t index = 0; index < sources.size(); ++index) {
        sources[index] = m_sources[index]->view();
    }
    m_canvas = Canvas::create(*m_order.m_brush, "fullSkin", FULL_SKIN_TEXELS, FULL_SKIN_TEXELS, sizeof(SkinPaint));
    return m_canvas != nullptr &&
           m_canvas->paint(std::as_bytes(std::span(&m_order.m_paint, 1)), sources, m_order.m_marks(sources));
}

std::vector<Rhi::TextureViewHandle> SkinMaps::views() const {
    std::vector<Rhi::TextureViewHandle> views;
    if (m_canvas != nullptr) {
        views.push_back(m_canvas->view());
        views.insert(views.end(), m_order.m_others.begin(), m_order.m_others.end());
    }
    return views;
}

std::uint32_t SkinMaps::side() const noexcept {
    return FULL_SKIN_TEXELS;
}

ClothMaps::ClothMaps(Rhi::RenderDeviceInterface& device, Order order) : m_device(device), m_order(std::move(order)) {
}

bool ClothMaps::step() {
    std::optional<Design>& design = m_order.m_design;
    const std::size_t works = design.has_value() ? 3 : 2;
    if (m_hasFailed || m_done == works) {
        return false;
    }
    switch (m_done++) {
        case 0:
            m_hasFailed = !readNormals();
            break;
        case 1:
            m_hasFailed = design.has_value() ? !readCut(*design, m_cut)
                                             : !read(m_order.m_colours, GpuTexture::Kind::COLOUR, m_colours);
            break;
        default:
            m_hasFailed = !paint(*design);
            m_cut = nullptr;
            break;
    }
    return !m_hasFailed && m_done < works;
}

bool ClothMaps::read(Source& source, GpuTexture::Kind kind, std::unique_ptr<GpuTexture>& texture) {
    if (source.m_file.empty()) {
        return true;
    }
    const std::optional<ColourImage> image =
        decodeImage(std::exchange(source.m_file, {}), FULL_PICTURE_TEXELS, kind == GpuTexture::Kind::COLOUR);
    texture = image.has_value() ? GpuTexture::create(m_device, "fullCloth", *image, kind) : nullptr;
    return texture != nullptr;
}

bool ClothMaps::readNormals() {
    if (m_order.m_finish.empty() || m_order.m_normals.m_file.empty()) {
        return read(m_order.m_normals, GpuTexture::Kind::PAIRS, m_normals);
    }
    std::optional<ColourImage> normals =
        decodeImage(std::exchange(m_order.m_normals.m_file, {}), FULL_PICTURE_TEXELS, false);
    const std::optional<ColourImage> finish =
        decodeImage(std::exchange(m_order.m_finish, {}), FULL_PICTURE_TEXELS, false);
    const std::optional<ColourImage> detail =
        normals.has_value() && finish.has_value() ? detailImage(std::move(*normals), *finish) : std::nullopt;
    m_normals =
        detail.has_value() ? GpuTexture::create(m_device, "fullDetail", *detail, GpuTexture::Kind::VALUES) : nullptr;
    return m_normals != nullptr;
}

bool ClothMaps::readCut(Design& design, std::unique_ptr<GpuTexture>& texture) {
    if (design.m_cut.m_file.empty()) {
        return true;
    }
    std::optional<ColourImage> zones = decodeImage(std::exchange(design.m_cut.m_file, {}), FULL_PICTURE_TEXELS, false);
    const std::optional<ColourImage> shade = decodeImage(std::exchange(design.m_shade, {}), FULL_PICTURE_TEXELS, false);
    const std::optional<ColourImage> cut =
        zones.has_value() && shade.has_value() ? cutImage(std::move(*zones), *shade) : std::nullopt;
    texture = cut.has_value()
                  ? GpuTexture::create(m_device, "fullCut", *cut, GpuTexture::Kind::VALUES, GpuTexture::Levels::FIRST)
                  : nullptr;
    return texture != nullptr;
}

bool ClothMaps::paint(const Design& design) {
    const std::array sources{m_cut != nullptr ? m_cut->view() : design.m_cut.m_shown, design.m_panels};
    m_canvas =
        Canvas::create(*design.m_brush, "fullCloth", FULL_CLOTH_TEXELS, FULL_CLOTH_TEXELS, design.m_paint.size());
    return m_canvas != nullptr && m_canvas->paint(design.m_paint, sources, design.m_prints(sources));
}

std::vector<Rhi::TextureViewHandle> ClothMaps::views() const {
    if (m_hasFailed) {
        return {};
    }
    const Rhi::TextureViewHandle colours = m_colours != nullptr ? m_colours->view() : m_order.m_colours.m_shown;
    return {
        m_canvas != nullptr ? m_canvas->view() : colours,
        m_normals != nullptr ? m_normals->view() : m_order.m_normals.m_shown,
        m_order.m_weave};
}

std::uint32_t ClothMaps::side() const noexcept {
    return m_order.m_design.has_value() ? FULL_CLOTH_TEXELS : FULL_PICTURE_TEXELS;
}

}  // namespace MakersDozen::Creator
