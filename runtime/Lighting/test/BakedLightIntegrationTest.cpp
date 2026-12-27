#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <string_view>

#include "Junk/Core/SphericalHarmonics.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Lighting/BakedLight.h"

namespace MakersDozen::Lighting {
namespace {

using Junk::Core::Vec3;

/// Bakes lights for a Vulkan device; its tests are skipped where there is none.
class BakedLightIntegrationTest : public testing::Test {
protected:
    void SetUp() override {
        m_device = Junk::RhiVulkan::createVulkanDevice(
            {.m_validation = false,
             .m_onError = [](Junk::Rhi::DeviceError, std::string_view message) { ADD_FAILURE() << message; }});
        if (m_device == nullptr) {
            GTEST_SKIP() << "no Vulkan device";
        }
    }

    std::unique_ptr<Junk::Rhi::RenderDeviceInterface> m_device;
};

TEST_F(BakedLightIntegrationTest, IsAsBrightOnAverageAsEvenLight) {
    const auto light = BakedLight::create(*m_device, "even", [](const Vec3&) { return Vec3{1.0f, 2.0f, 0.5f}; });
    ASSERT_NE(light, nullptr);

    ASSERT_TRUE(isValid(light->environment()));
    const Vec3 average = environmentAverage(light->environment(), {});
    EXPECT_NEAR(average.x, 1.0f, 0.01f);
    EXPECT_NEAR(average.y, 2.0f, 0.02f);
    EXPECT_NEAR(average.z, 0.5f, 0.005f);
}

TEST_F(BakedLightIntegrationTest, KeepsWhereLightComesFrom) {
    const auto light = BakedLight::create(*m_device, "sloped", [](const Vec3& direction) {
        return Vec3{1.0f + direction.x, 1.0f + direction.y, 1.0f - direction.z};
    });
    ASSERT_NE(light, nullptr);

    for (const Vec3 direction : {Vec3{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.6f, 0.0f, -0.8f}}) {
        const auto basis = Junk::Core::shBasisL2(direction);
        Vec3 arriving;
        for (std::size_t index = 0; index < basis.size(); ++index) {
            arriving = arriving + light->environment().m_radiance[index].xyz() * basis[index];
        }
        EXPECT_NEAR(arriving.x, 1.0f + direction.x, 0.02f);
        EXPECT_NEAR(arriving.y, 1.0f + direction.y, 0.02f);
        EXPECT_NEAR(arriving.z, 1.0f - direction.z, 0.02f);
    }
}

}  // namespace
}  // namespace MakersDozen::Lighting
