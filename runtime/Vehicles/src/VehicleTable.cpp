#include "VehicleTable.h"

#include <algorithm>
#include <bit>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Vehicles {
namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr std::string_view LABEL = "vehicles";
constexpr std::uint32_t LARGEST = 0x7BFF;
/// The exponent of the smallest normal half float, in the bits of a float.
constexpr std::uint32_t SMALLEST_EXPONENT = 113;

std::uint16_t halfOf(float value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t sign = (bits >> 16U) & 0x8000U;
    const std::uint32_t exponent = (bits >> 23U) & 0xFFU;
    const std::uint32_t mantissa = bits & 0x7FFFFFU;
    if (exponent < SMALLEST_EXPONENT) {
        const std::uint32_t shift = SMALLEST_EXPONENT - exponent + 13U;
        const std::uint32_t small = shift > 24U ? 0U : ((mantissa | 0x800000U) + (1U << (shift - 1U))) >> shift;
        return static_cast<std::uint16_t>(sign | small);
    }
    const std::uint32_t large = ((exponent - SMALLEST_EXPONENT + 1U) << 10U) + ((mantissa + 0x1000U) >> 13U);
    return static_cast<std::uint16_t>(sign | std::min(large, LARGEST));
}

}  // namespace

HalfTexel halfTexel(const Junk::Core::Vec4& value) noexcept {
    return {halfOf(value.x), halfOf(value.y), halfOf(value.z), halfOf(value.w)};
}

VehicleTable::VehicleTable(Junk::Rhi::RenderDeviceInterface& device) : m_device(device) {
}

VehicleTable::~VehicleTable() {
    if (!m_view.isNull()) {
        m_device.release(m_view);
    }
    if (!m_texture.isNull()) {
        m_device.release(m_texture);
    }
}

std::unique_ptr<VehicleTable>
VehicleTable::create(Junk::Rhi::RenderDeviceInterface& device, std::uint32_t columns, std::uint32_t rows) {
    std::unique_ptr<VehicleTable> table(new VehicleTable(device));
    const auto texture = device.createTexture(
        {.m_label = LABEL,
         .m_size = {.m_width = columns, .m_height = rows},
         .m_format = Junk::Rhi::TextureFormat::RGBA16_FLOAT,
         .m_usage = Junk::Rhi::TextureUsage::TEXTURE_BINDING | Junk::Rhi::TextureUsage::COPY_DST});
    if (!texture) {
        JUNK_LOG_ERROR(TAG, "createTableFailed: reason=texture, columns=", columns, ", rows=", rows);
        return nullptr;
    }
    table->m_texture = texture.value();
    const auto view = device.createTextureView(table->m_texture, {.m_label = LABEL});
    if (!view) {
        JUNK_LOG_ERROR(TAG, "createTableFailed: reason=view");
        return nullptr;
    }
    table->m_view = view.value();
    for (std::uint32_t row = rows; row > 0; --row) {
        table->m_free.push_back(static_cast<std::int32_t>(row - 1));
    }
    return table;
}

std::int32_t VehicleTable::takeRow() {
    if (m_free.empty()) {
        JUNK_LOG_ERROR(TAG, "takeRowFailed: reason=full");
        return -1;
    }
    const std::int32_t row = m_free.back();
    m_free.pop_back();
    return row;
}

void VehicleTable::giveBack(std::int32_t row) {
    if (row >= 0) {
        m_free.push_back(row);
    }
}

bool VehicleTable::write(std::int32_t row, std::uint32_t column, std::span<const HalfTexel> texels) {
    const auto count = static_cast<std::uint32_t>(texels.size());
    const auto written = m_device.writeTexture(
        {.m_texture = m_texture, .m_origin = {.m_x = column, .m_y = static_cast<std::uint32_t>(row)}},
        std::as_bytes(texels),
        {.m_bytesPerRow = count * static_cast<std::uint32_t>(sizeof(HalfTexel)), .m_rowsPerImage = 1},
        {.m_width = count, .m_height = 1});
    if (!written) {
        JUNK_LOG_ERROR(TAG, "writeTableFailed: reason=device, row=", row);
        return false;
    }
    return true;
}

Junk::Rhi::TextureViewHandle VehicleTable::view() const noexcept {
    return m_view;
}

}  // namespace MakersDozen::Vehicles
