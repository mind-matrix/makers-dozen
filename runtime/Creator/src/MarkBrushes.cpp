#include "MarkBrushes.h"

#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Shaders/SkinScar.h"
#include "Junk/Shaders/SkinTattoo.h"

namespace MakersDozen::Creator {

namespace {

namespace Rhi = Junk::Rhi;

constexpr std::string_view TAG = "Creator";

constexpr std::array POINT{
    Rhi::VertexAttribute{
        .m_format = Rhi::VertexFormat::UNORM16X2,
        .m_offset = offsetof(SkinCharts::Point, m_uv),
        .m_shaderLocation = 0},
    Rhi::VertexAttribute{
        .m_format = Rhi::VertexFormat::SNORM16X2,
        .m_offset = offsetof(SkinCharts::Point, m_place),
        .m_shaderLocation = 1},
};

std::vector<std::byte> bytesOf(const MarkPaint& paint) {
    const std::span<const std::byte> bytes = std::as_bytes(std::span(&paint, 1));
    return {bytes.begin(), bytes.end()};
}

}  // namespace

MarkBrushes::MarkBrushes(Rhi::RenderDeviceInterface& device, std::unique_ptr<SkinCharts> charts) :
        m_device(device), m_charts(std::move(charts)) {
}

MarkBrushes::~MarkBrushes() {
    for (const Rhi::BufferHandle buffer : {m_points, m_corners}) {
        if (!buffer.isNull()) {
            m_device.release(buffer);
        }
    }
}

std::unique_ptr<MarkBrushes>
MarkBrushes::create(Rhi::RenderDeviceInterface& device, std::unique_ptr<SkinCharts> charts, Rhi::TextureFormat format) {
    const BrushStroke stroke{
        .m_beyond = Rhi::AddressMode::REPEAT,
        .m_isPrint = true,
        .m_keepsAlpha = true,
        .m_vertices = Rhi::VertexBufferLayout{.m_arrayStride = sizeof(SkinCharts::Point), .m_attributes = POINT}};
    std::unique_ptr<MarkBrushes> marks(new MarkBrushes(device, std::move(charts)));
    marks->m_tattoo = CanvasBrush::create(device, "skinTattoo", Junk::Shaders::SkinTattoo::package(), format, stroke);
    marks->m_scar = CanvasBrush::create(device, "skinScar", Junk::Shaders::SkinScar::package(), format, stroke);
    const bool created =
        marks->m_tattoo != nullptr && marks->m_scar != nullptr &&
        marks->upload(marks->m_points, std::as_bytes(marks->m_charts->points()), Rhi::BufferUsage::VERTEX) &&
        marks->upload(marks->m_corners, std::as_bytes(marks->m_charts->corners()), Rhi::BufferUsage::INDEX);
    return created ? std::move(marks) : nullptr;
}

bool MarkBrushes::upload(Rhi::BufferHandle& buffer, std::span<const std::byte> bytes, Rhi::BufferUsage usage) {
    const auto created = m_device.createBuffer(
        {.m_label = "skinCharts", .m_size = bytes.size(), .m_usage = usage | Rhi::BufferUsage::COPY_DST});
    if (created) {
        buffer = created.value();
    }
    if (!created || !m_device.writeBuffer(buffer, 0, bytes)) {
        JUNK_LOG_ERROR(TAG, "createMarksFailed: reason=device, bytes=", bytes.size());
        return false;
    }
    return true;
}

std::vector<CanvasPrint> MarkBrushes::prints(
    const CharacterRecipe& recipe,
    std::span<const Junk::Core::Vec3> points,
    const SkinPaint& skin,
    std::span<const Rhi::TextureViewHandle> sources,
    const PictureOf& pictureOf) const {
    std::vector<CanvasPrint> prints;
    const auto add = [&](const SkinMark& mark, const CanvasBrush& brush, float shape) -> CanvasPrint& {
        const SkinCharts::Part chart = m_charts->chartOf(mark.m_place);
        return prints.emplace_back(CanvasPrint{
            .m_brush = &brush,
            .m_uniforms = bytesOf(paintFor(mark, skin, m_charts->laid(mark, points), shape)),
            .m_sources = {sources.begin(), sources.end()},
            .m_mesh = CanvasPrint::Mesh{
                .m_vertices = m_points,
                .m_indices = m_corners,
                .m_firstIndex = chart.m_firstCorner,
                .m_indexCount = chart.m_corners}});
    };
    for (const SkinMark& tattoo : recipe.m_tattoos) {
        if (const std::optional<Picture> picture = pictureOf(tattoo.m_print); picture.has_value()) {
            add(tattoo, *m_tattoo, picture->m_shape).m_sources.push_back(picture->m_view);
        }
    }
    for (const SkinMark& scar : recipe.m_scars) {
        if (scar.m_print.m_number != 0) {
            add(scar, *m_scar, 1.0f);
        }
    }
    return prints;
}

}  // namespace MakersDozen::Creator
