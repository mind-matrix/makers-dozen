#pragma once

#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/Environment.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/Rhi/ResourceHandle.h"

namespace MakersDozen::Creator {

/// The light arriving in a photographer's studio from `direction`, a unit vector: a dim room with softboxes. Linear.
[[nodiscard]] Junk::Core::Vec3 studioRadiance(const Junk::Core::Vec3& direction);

/// The studio as an environment the engine lights and mirrors, worked out when it is created.
class StudioLight final {
public:
    /// Returns `nullptr`, after logging the reason, when the device fails. `device` must outlive the studio.
    [[nodiscard]] static std::unique_ptr<StudioLight> create(Junk::Rhi::RenderDeviceInterface& device);

    ~StudioLight();
    StudioLight(const StudioLight&) = delete;
    StudioLight& operator=(const StudioLight&) = delete;

    /// Valid while the studio lives.
    [[nodiscard]] const Junk::Render::Environment& environment() const noexcept;

private:
    explicit StudioLight(Junk::Rhi::RenderDeviceInterface& device);

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Rhi::TextureHandle m_texture{};
    Junk::Render::Environment m_environment{};
};

}  // namespace MakersDozen::Creator
