#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Rhi/RenderDeviceInterface.h"

namespace MakersDozen::Vehicles {

/// Four half floats.
using HalfTexel = std::array<std::uint16_t, 4>;

/// `value`, whose parts must be finite, as the closest half floats.
[[nodiscard]] HalfTexel halfTexel(const Junk::Core::Vec4& value) noexcept;

/// The texture in which the shaders look up what vehicles look like: a row of texels for each.
class VehicleTable final {
public:
    /// Creates a table of `rows` rows with `columns` texels each. Returns `nullptr`, after logging the reason, when the
    /// device fails. `device` must outlive the table.
    [[nodiscard]] static std::unique_ptr<VehicleTable>
    create(Junk::Rhi::RenderDeviceInterface& device, std::uint32_t columns, std::uint32_t rows);

    ~VehicleTable();
    VehicleTable(const VehicleTable&) = delete;
    VehicleTable& operator=(const VehicleTable&) = delete;

    /// A row that nobody has taken, or -1, after logging that there is none.
    [[nodiscard]] std::int32_t takeRow();
    void giveBack(std::int32_t row);

    /// Writes `texels` to the row `row` from the column `column` on. Returns `false`, after logging the reason, when
    /// the device fails.
    bool write(std::int32_t row, std::uint32_t column, std::span<const HalfTexel> texels);

    [[nodiscard]] Junk::Rhi::TextureViewHandle view() const noexcept;

private:
    explicit VehicleTable(Junk::Rhi::RenderDeviceInterface& device);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Rhi::TextureViewHandle m_view{};
    std::vector<std::int32_t> m_free;
};

}  // namespace MakersDozen::Vehicles
