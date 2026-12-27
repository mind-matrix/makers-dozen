#pragma once

#include <functional>
#include <memory>
#include <string_view>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/Environment.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"

namespace MakersDozen::Lighting {

/// The light arriving at one place from a direction, a unit vector. Linear and not negative.
using Radiance = std::function<Junk::Core::Vec3(const Junk::Core::Vec3& direction)>;

/// Light from everywhere around that a function describes, as an environment the engine lights and mirrors, worked out
/// when it is created.
class BakedLight final {
public:
    /// The most light, in each colour, that is told apart from more.
    static constexpr float BRIGHTEST = 24.0f;

    /// Bakes `radiance` for `device`, which must outlive the light. Returns `nullptr`, after logging the reason, when
    /// the device fails.
    [[nodiscard]] static std::unique_ptr<BakedLight>
    create(Junk::Rhi::RenderDeviceInterface& device, std::string_view label, const Radiance& radiance);

    ~BakedLight();
    BakedLight(const BakedLight&) = delete;
    BakedLight& operator=(const BakedLight&) = delete;

    /// Valid while the light lives.
    [[nodiscard]] const Junk::Render::Environment& environment() const noexcept;

private:
    explicit BakedLight(Junk::Rhi::RenderDeviceInterface& device);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Render::Environment m_environment{};
};

}  // namespace MakersDozen::Lighting
