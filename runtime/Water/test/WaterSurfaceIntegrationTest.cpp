#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Render/Camera.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Water/WaterSurface.h"

namespace MakersDozen::Water {
namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr std::uint32_t WIDTH = 128;
constexpr std::uint32_t HEIGHT = 96;
/// The picture shows a place 6 metres ahead of the camera, which stands 3 metres above the water.
constexpr Vec3 EYE{0.0f, 3.0f, 6.0f};
constexpr float DOWNWARDS = -0.46f;

/// A picture, 4 bytes to a pixel, that is seen from `EYE`.
struct Picture {
    std::vector<std::uint8_t> m_bytes{};
    std::size_t m_rowBytes = 0;

    /// The channel `channel` of the pixel at `x` and `y`, shares of the picture from its top left.
    [[nodiscard]] int at(float x, float y, std::size_t channel) const {
        const auto column = static_cast<std::size_t>(x * static_cast<float>(WIDTH));
        const auto row = static_cast<std::size_t>(y * static_cast<float>(HEIGHT));
        return m_bytes[row * m_rowBytes + 4 * column + channel];
    }

    /// The sum of the differences to `other`.
    [[nodiscard]] long difference(const Picture& other) const {
        long total = 0;
        for (std::size_t index = 0; index < m_bytes.size(); ++index) {
            total += std::abs(long{m_bytes[index]} - long{other.m_bytes[index]});
        }
        return total;
    }
};

/// Draws water above a clear background of the brightest red with a Vulkan device; its tests are skipped where there is
/// none.
class WaterSurfaceIntegrationTest : public testing::TestWithParam<Render::QualityTier> {
protected:
    static void SetUpTestSuite() {
        s_device = Junk::RhiVulkan::createVulkanDevice(
            {.m_validation = false,
             .m_onError = [](Rhi::DeviceError, std::string_view message) { ADD_FAILURE() << message; }});
    }

    static void TearDownTestSuite() {
        s_device.reset();
    }

    void SetUp() override {
        if (s_device == nullptr) {
            GTEST_SKIP() << "no Vulkan device";
        }
        m_renderer = Render::ForwardRenderer::create(
            *s_device, {.m_colorFormat = Rhi::TextureFormat::RGBA8_UNORM, .m_sampleCount = 1});
        ASSERT_NE(m_renderer, nullptr);
        m_renderer->setClearColor({.m_red = 1.0, .m_green = 0.0, .m_blue = 0.0, .m_alpha = 1.0});
        m_scene = Render::SceneGraph::create(16);
        m_eye =
            m_scene->createEntity({.translation = EYE, .rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, DOWNWARDS)});
        m_scene->setComponent(*m_eye, Render::Camera{.verticalFovRadians = 0.7f, .nearZ = 0.1f, .farZ = 900.0f});
        const std::optional<Render::Entity> sun =
            m_scene->createEntity({.rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -1.2f)});
        m_scene->setComponent(
            *sun,
            Render::Light{.type = Render::LightType::DIRECTIONAL, .color = {1.0f, 1.0f, 1.0f}, .intensity = 3.0f});
        m_water = WaterSurface::create(*m_renderer, *m_scene, GetParam());
        ASSERT_NE(m_water, nullptr);
        m_texture =
            s_device
                ->createTexture(
                    {.m_label = "picture",
                     .m_size = {.m_width = WIDTH, .m_height = HEIGHT},
                     .m_format = Rhi::TextureFormat::RGBA8_UNORM,
                     .m_usage =
                         Rhi::TextureUsageFlags{Rhi::TextureUsage::RENDER_ATTACHMENT, Rhi::TextureUsage::COPY_SRC}})
                .value();
        m_view = s_device->createTextureView(m_texture, {}).value();
    }

    void TearDown() override {
        if (s_device != nullptr) {
            s_device->release(m_view);
            s_device->release(m_texture);
        }
    }

    [[nodiscard]] Picture draw(std::span<const HullOpening> openings = {}, std::span<const HullMirror> mirrors = {}) {
        EXPECT_TRUE(m_water->update(m_lake, {}, openings, mirrors));
        m_scene->updateWorldMatrices();
        EXPECT_TRUE(
            m_renderer->render(*m_scene, *m_eye, {.m_view = m_view, .m_width = WIDTH, .m_height = HEIGHT}).hasValue());
        std::optional<Picture> picture;
        const Rhi::DeviceResult isReading = s_device->readTexture(
            {.m_texture = m_texture}, {.m_width = WIDTH, .m_height = HEIGHT}, [&](const Rhi::TextureReadResult& read) {
                picture.emplace();
                if (read) {
                    const auto texels = read.value().m_texels;
                    picture->m_rowBytes = read.value().m_bytesPerRow;
                    picture->m_bytes.assign(
                        reinterpret_cast<const std::uint8_t*>(texels.data()),
                        reinterpret_cast<const std::uint8_t*>(texels.data()) + texels.size());
                }
            });
        EXPECT_TRUE(isReading.hasValue());
        while (isReading.hasValue() && !picture.has_value()) {
            s_device->processEvents();
        }
        return picture.value_or(Picture{});
    }

    inline static std::unique_ptr<Rhi::RenderDeviceInterface> s_device;
    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<WaterSurface> m_water;
    std::optional<Render::Entity> m_eye;
    Rhi::TextureHandle m_texture{};
    Rhi::TextureViewHandle m_view{};
    Lake m_lake{{.m_waves = 0.0f, .m_wind = {}, .m_gusts = 0.0f}};
};

TEST_P(WaterSurfaceIntegrationTest, IsDrawnWhenItIsShown) {
    const Picture without = draw();
    EXPECT_EQ(without.at(0.5f, 0.5f, 0), 255);
    m_water->show(true);
    const Picture with = draw();
    EXPECT_LT(with.at(0.5f, 0.5f, 0), 150);
    EXPECT_LT(with.at(0.1f, 0.9f, 0), 150);
    m_water->show(false);
    EXPECT_EQ(draw().difference(without), 0);
}

TEST_P(WaterSurfaceIntegrationTest, StaysOutOfHulls) {
    m_water->show(true);
    HullOpening opening{.m_rear = -1.0f, .m_front = 1.0f, .m_bottom = -0.5f, .m_top = 0.5f};
    for (std::array<float, HullOpening::HEIGHTS>& widths : opening.m_halfWidths) {
        widths.fill(0.8f);
    }
    const Picture picture = draw(std::span(&opening, 1));
    EXPECT_EQ(picture.at(0.5f, 0.5f, 0), 255);
    EXPECT_LT(picture.at(0.1f, 0.5f, 0), 150);
    opening.m_place.translation.x = 3.0f;
    EXPECT_LT(draw(std::span(&opening, 1)).at(0.5f, 0.5f, 0), 150);
}

TEST_P(WaterSurfaceIntegrationTest, MirrorsBoats) {
    m_water->show(true);
    const Picture without = draw();
    HullMirror boat{
        .m_rear = -4.0f, .m_front = 4.0f, .m_halfWidth = 0.6f, .m_top = 3.0f, .m_colour = {0.0f, 9.0f, 0.0f}};
    boat.m_place = {.translation = {0.0f, 0.0f, -4.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 1.5708f)};
    const Picture with = draw({}, std::span(&boat, 1));
    EXPECT_GT(with.at(0.5f, 0.5f, 1), without.at(0.5f, 0.5f, 1) + 10);
}

TEST_P(WaterSurfaceIntegrationTest, ShowsWavesAndWakes) {
    m_water->show(true);
    const Picture still = draw();
    m_lake.wakes().push({}, 1.0f, 0.0f, 1.0f);
    const Picture foaming = draw();
    m_lake.advance(0.05f);
    const Picture advanced = draw();
    EXPECT_GT(advanced.difference(still), 1000);
    EXPECT_EQ(foaming.difference(still), 0);
    m_lake.wakes().clear();
    m_lake.setWeather({.m_waves = 0.5f, .m_wind = {5.0f, 0.0f, 0.0f}});
    EXPECT_GT(draw().difference(advanced), 1000);
}

TEST_P(WaterSurfaceIntegrationTest, ShowsSprayAboveTheWater) {
    m_water->show(true);
    const Picture without = draw();
    m_lake.spray().toss({0.0f, 0.4f, 0.0f}, {0.0f, 2.0f, 0.0f}, 0.3f, 30.0f);
    m_lake.spray().advance(0.1f, {});
    const Picture with = draw();
    EXPECT_GT(with.difference(without), 5000);
    m_water->show(false);
    const Picture hidden = draw();
    EXPECT_EQ(hidden.at(0.5f, 0.5f, 0), 255);
    EXPECT_EQ(hidden.at(0.5f, 0.35f, 0), 255);
}

TEST_P(WaterSurfaceIntegrationTest, TakesItsColourFromItsLook) {
    m_water->show(true);
    const Picture usual = draw();
    m_water->setLook({.m_deep = {0.5f, 0.02f, 0.02f}});
    EXPECT_GT(draw().at(0.5f, 0.8f, 0), usual.at(0.5f, 0.8f, 0) + 30);
}

INSTANTIATE_TEST_SUITE_P(
    Tiers,
    WaterSurfaceIntegrationTest,
    testing::Values(Render::QualityTier::LOW, Render::QualityTier::HIGH));

}  // namespace
}  // namespace MakersDozen::Water
