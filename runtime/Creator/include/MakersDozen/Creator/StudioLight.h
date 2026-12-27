#pragma once

#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/Environment.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "MakersDozen/Lighting/BakedLight.h"

namespace MakersDozen::Creator {

/// The light arriving in a photographer's studio from `direction`, a unit vector: a dim room with softboxes. Linear.
[[nodiscard]] Junk::Core::Vec3 studioRadiance(const Junk::Core::Vec3& direction);

/// The studio as an environment the engine lights and mirrors, worked out when it is created.
class StudioLight final {
public:
    /// Returns `nullptr`, after logging the reason, when the device fails. `device` must outlive the studio.
    [[nodiscard]] static std::unique_ptr<StudioLight> create(Junk::Rhi::RenderDeviceInterface& device);

    /// Valid while the studio lives.
    [[nodiscard]] const Junk::Render::Environment& environment() const noexcept;

private:
    explicit StudioLight(std::unique_ptr<Lighting::BakedLight> light);

    std::unique_ptr<Lighting::BakedLight> m_light;
};

}  // namespace MakersDozen::Creator
