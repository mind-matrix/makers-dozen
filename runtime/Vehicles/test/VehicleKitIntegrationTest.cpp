#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Render/Camera.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "Junk/RhiVulkan/VulkanContext.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles {
namespace {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;

using Junk::Core::Quat;
using Junk::Core::Vec3;

constexpr std::uint32_t WIDTH = 160;
constexpr std::uint32_t HEIGHT = 96;
constexpr float FIELD_OF_VIEW = 0.6f;
constexpr std::uint32_t RED = 0xC01010;
constexpr std::uint32_t BLUE = 0x1020C0;

/// A picture, 4 bytes to a pixel.
struct Picture {
    std::vector<std::uint8_t> m_bytes{};
    std::size_t m_rowBytes = 0;

    /// How much more red than blue there is, summed over all pixels.
    [[nodiscard]] long redness() const {
        return sum([](const std::uint8_t* pixel) { return long{pixel[0]} - long{pixel[2]}; });
    }

    [[nodiscard]] long brightness() const {
        return sum([](const std::uint8_t* pixel) { return long{pixel[0]} + long{pixel[1]} + long{pixel[2]}; });
    }

    /// The sum of the differences to `other`.
    [[nodiscard]] long difference(const Picture& other) const {
        long total = 0;
        for (std::size_t index = 0; index < m_bytes.size(); ++index) {
            total += std::abs(long{m_bytes[index]} - long{other.m_bytes[index]});
        }
        return total;
    }

private:
    template <typename Measure>
    [[nodiscard]] long sum(Measure measure) const {
        long total = 0;
        for (std::size_t row = 0; row < HEIGHT; ++row) {
            for (std::size_t column = 0; column < WIDTH; ++column) {
                total += measure(m_bytes.data() + row * m_rowBytes + 4 * column);
            }
        }
        return total;
    }
};

/// Something that slides backwards along the doors on the left.
constexpr Scrape ALONG_THE_DOORS{
    .m_point = {0.9f, 0.7f, 0.0f},
    .m_slide = {0.0f, 0.0f, -1.2f},
    .m_normal = {1.0f, 0.0f, 0.0f},
    .m_radius = 0.3f,
    .m_force = 1.0f};
/// How far beside the camera's view a vehicle is not in the picture, in metres.
constexpr float OUT_OF_SIGHT = -40.0f;

/// Draws vehicles by daylight with a Vulkan device; its tests are skipped where there is none.
class VehicleKitIntegrationTest : public testing::Test {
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
        m_scene = Render::SceneGraph::create(1024);
        m_showroom = Showroom::create(*m_renderer, *m_scene, Setting::DAY, {.m_shadowTexels = 512});
        ASSERT_NE(m_showroom, nullptr);
        m_kit = VehicleKit::create(*m_renderer, *m_scene, Render::QualityTier::HIGH, CAPACITY);
        ASSERT_NE(m_kit, nullptr);
        m_eye = m_scene->createEntity(
            {.translation = EYE,
             .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * std::numbers::pi_v<float>)});
        ASSERT_TRUE(m_eye.has_value());
        m_scene->setComponent(
            *m_eye, Render::Camera{.verticalFovRadians = FIELD_OF_VIEW, .nearZ = 0.1f, .farZ = 900.0f});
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

    /// Moves `vehicle` on until everything about it has settled, `distance` metres to the side of the camera.
    static void settle(Vehicle& vehicle, float distance = 0.0f) {
        const VehiclePlace place = levelPlace(vehicle.frame(), {.translation = {-distance, 0.0f, 0.0f}});
        for (int step = 0; step < 4; ++step) {
            vehicle.update(1.0f, place, EYE, PIXELS_PER_METRE);
        }
    }

    [[nodiscard]] Picture draw() {
        m_scene->updateWorldMatrices();
        const auto drawn =
            m_renderer->render(*m_scene, *m_eye, {.m_view = m_view, .m_width = WIDTH, .m_height = HEIGHT});
        EXPECT_TRUE(drawn.hasValue());
        m_statistics = drawn.hasValue() ? drawn.value() : Render::RenderStatistics{};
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

    static constexpr std::uint32_t CAPACITY = 3;
    static constexpr Vec3 EYE{8.0f, 0.8f, 0.0f};
    static inline const float PIXELS_PER_METRE = 0.5f * static_cast<float>(HEIGHT) / std::tan(0.5f * FIELD_OF_VIEW);
    static inline std::unique_ptr<Rhi::RenderDeviceInterface> s_device;

    std::unique_ptr<Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Render::SceneGraph> m_scene;
    std::unique_ptr<Showroom> m_showroom;
    std::unique_ptr<VehicleKit> m_kit;
    std::optional<Render::Entity> m_eye;
    Rhi::TextureHandle m_texture{};
    Rhi::TextureViewHandle m_view{};
    Render::RenderStatistics m_statistics{};
};

VehicleRecipe painted(std::uint32_t colour) {
    VehicleRecipe recipe;
    recipe.m_colour = colour;
    recipe.m_finish = PaintFinish::SOLID;
    return recipe;
}

TEST_F(VehicleKitIntegrationTest, DrawsAVehicleInItsColour) {
    const Picture empty = draw();
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture red = draw();

    ASSERT_TRUE(vehicle->show(painted(BLUE)));
    settle(*vehicle);
    const Picture blue = draw();

    EXPECT_GT(red.difference(empty), 100000);
    EXPECT_GT(red.redness(), empty.redness() + 100000);
    EXPECT_LT(blue.redness(), empty.redness() - 100000);
}

TEST_F(VehicleKitIntegrationTest, ShowsItsLiveryAndItsWearOnItsPaint) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    const VehiclePlace tilted =
        levelPlace(vehicle->frame(), {.rotation = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -0.6f)});
    const auto drawAs = [&](const VehicleRecipe& recipe) {
        EXPECT_TRUE(vehicle->show(recipe));
        for (int step = 0; step < 4; ++step) {
            vehicle->update(1.0f, tilted, EYE, PIXELS_PER_METRE);
        }
        return draw();
    };
    VehicleRecipe plain = painted(RED);
    plain.m_secondColour = BLUE;
    const Picture before = drawAs(plain);
    for (std::uint32_t livery = 1; livery < static_cast<std::uint32_t>(Livery::COUNT); ++livery) {
        VehicleRecipe recipe = plain;
        recipe.m_livery = static_cast<Livery>(livery);
        EXPECT_LT(drawAs(recipe).redness(), before.redness() - 10000) << livery;
    }
    VehicleRecipe worn = plain;
    worn.m_wear = 1.0f;
    EXPECT_GT(drawAs(worn).difference(before), 10000);
}

TEST_F(VehicleKitIntegrationTest, FitsItsLiveryToTheSizeOfACycle) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    const auto rednessOf = [&](const VehicleRecipe& recipe) {
        EXPECT_TRUE(vehicle->show(recipe));
        settle(*vehicle);
        return static_cast<float>(draw().redness());
    };
    for (const BodyStyle style :
         {BodyStyle::SCOOTER, BodyStyle::RACING_BIKE, BodyStyle::DIRT_BIKE, BodyStyle::QUAD_BIKE, BodyStyle::BICYCLE}) {
        VehicleRecipe recipe = painted(RED);
        recipe.m_body = style;
        recipe.m_secondColour = BLUE;
        const float red = rednessOf(recipe);
        recipe.m_livery = Livery::ROOF;
        const float both = rednessOf(recipe);
        recipe.m_livery = Livery::NONE;
        recipe.m_colour = BLUE;
        const float blue = rednessOf(recipe);

        EXPECT_GT(both, blue + 0.1f * (red - blue)) << static_cast<int>(style);
        EXPECT_LT(both, blue + 0.9f * (red - blue)) << static_cast<int>(style);
    }
}

TEST_F(VehicleKitIntegrationTest, SharesTheShapeOfVehiclesThatDifferInColourOnly) {
    const auto first = m_kit->vehicle(painted(RED));
    const auto second = m_kit->vehicle(painted(BLUE));
    VehicleRecipe longer = painted(RED);
    longer.m_length = 1.0f;
    ASSERT_NE(second, nullptr);
    EXPECT_EQ(m_kit->shapeCount(), 1u);

    ASSERT_TRUE(second->show(longer));

    EXPECT_EQ(m_kit->shapeCount(), 2u);
}

TEST_F(VehicleKitIntegrationTest, DrawsVehiclesOfOneShapeWithTheCallsOfOne) {
    m_renderer->setLodSettings({.m_fadeBand = 0.0f});
    const auto first = m_kit->vehicle(painted(RED));
    ASSERT_NE(first, nullptr);
    settle(*first, 6.0f);
    std::ignore = draw();
    const std::uint32_t callsOfOne = m_statistics.m_drawCalls;
    const std::uint32_t drawsOfOne = m_statistics.m_draws;

    const auto second = m_kit->vehicle(painted(BLUE));
    ASSERT_NE(second, nullptr);
    settle(*second, 6.0f);
    std::ignore = draw();

    EXPECT_GT(m_statistics.m_draws, drawsOfOne);
    EXPECT_EQ(m_statistics.m_drawCalls, callsOfOne);
}

TEST_F(VehicleKitIntegrationTest, DrawsAFarVehicleWithFewerTriangles) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    for (std::size_t level = 1; level < LEVEL_COUNT; ++level) {
        EXPECT_LT(vehicle->triangles()[level], vehicle->triangles()[level - 1]) << level;
    }
    settle(*vehicle);
    std::ignore = draw();
    const std::uint32_t near = m_statistics.m_draws;

    settle(*vehicle, 120.0f);
    std::ignore = draw();

    EXPECT_LT(m_statistics.m_draws, near);
    EXPECT_GT(m_statistics.m_draws, 0u);
}

TEST_F(VehicleKitIntegrationTest, TellsAtWhichLevelItIsDrawn) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    m_renderer->setLodSettings({.m_maxScreenError = 0.1f, .m_fadeBand = 0.0f});
    settle(*vehicle);
    EXPECT_EQ(vehicle->level(), 0u);

    settle(*vehicle, 1500.0f);
    EXPECT_EQ(vehicle->level(), LEVEL_COUNT - 1);
}

TEST_F(VehicleKitIntegrationTest, IsDrawnInPartsWhileADoorIsOpen) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    m_renderer->setLodSettings({.m_maxScreenError = vehicle->screenErrorFor(FIRST_WHOLE_LEVEL), .m_fadeBand = 0.0f});
    settle(*vehicle);
    ASSERT_EQ(vehicle->level(), FIRST_WHOLE_LEVEL);

    vehicle->open(Part::DOOR_FRONT_LEFT, 1.0f);
    settle(*vehicle);

    EXPECT_EQ(vehicle->level(), FIRST_WHOLE_LEVEL - 1);
}

TEST_F(VehicleKitIntegrationTest, LooksTheSameFromItsRightInOnePieceAndInParts) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    const VehiclePlace place =
        levelPlace(vehicle->frame(), {.rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::numbers::pi_v<float>)});
    const auto drawOpened = [&](float share) {
        vehicle->open(Part::BONNET, share);
        for (int step = 0; step < 4; ++step) {
            vehicle->update(1.0f, place, EYE, PIXELS_PER_METRE);
            EXPECT_TRUE(
                m_renderer->setLodSettings({.m_maxScreenError = vehicle->screenErrorFor(0), .m_fadeBand = 0.0f}));
        }
        return draw();
    };

    const Picture inParts = drawOpened(1.0e-4f);

    EXPECT_LT(drawOpened(0.0f).difference(inParts), 200);
}

TEST_F(VehicleKitIntegrationTest, HasTheTrianglesOfItsEngineOnlyWhileThatIsSeen) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const std::array<std::size_t, LEVEL_COUNT> shut = vehicle->triangles();
    const VehicleShape shape = shapeOf(vehicle->recipe(), 0);

    vehicle->open(Part::DOOR_FRONT_LEFT, 1.0f);
    settle(*vehicle);
    EXPECT_EQ(vehicle->triangles(), shut);

    vehicle->open(Part::BONNET, 1.0f);
    settle(*vehicle);
    EXPECT_EQ(vehicle->triangles().front(), shut.front() + shape.coveredTriangleCount());

    vehicle->open(Part::BONNET, 0.0f);
    settle(*vehicle);
    EXPECT_EQ(vehicle->triangles(), shut);
}

TEST_F(VehicleKitIntegrationTest, KnowsTheSettingsForEveryLevel) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    std::vector<Picture> pictures;
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        settle(*vehicle);
        ASSERT_TRUE(
            m_renderer->setLodSettings({.m_maxScreenError = vehicle->screenErrorFor(level), .m_fadeBand = 0.0f}));
        settle(*vehicle);
        EXPECT_EQ(vehicle->level(), level);
        pictures.push_back(draw());
        for (std::size_t finer = 0; finer < level; ++finer) {
            EXPECT_GT(pictures.back().difference(pictures[finer]), 0) << level << " and " << finer;
        }
    }
}

TEST_F(VehicleKitIntegrationTest, KnowsSettingsForAViewerInside) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);

    settle(*vehicle, -EYE.x);

    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        EXPECT_TRUE(m_renderer->setLodSettings({.m_maxScreenError = vehicle->screenErrorFor(level)})) << level;
    }
}

TEST_F(VehicleKitIntegrationTest, ShowsDentsUntilTheyAreRepaired) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture before = draw();

    vehicle->hit({.m_point = {0.9f, 0.7f, 0.3f}, .m_velocity = {-12.0f, 0.0f, 0.0f}, .m_radius = 0.6f});
    settle(*vehicle);
    const Picture dented = draw();
    vehicle->repair();
    settle(*vehicle);

    EXPECT_GT(dented.difference(before), 20000);
    EXPECT_EQ(draw().difference(before), 0);
}

TEST_F(VehicleKitIntegrationTest, ShowsScratchesUntilTheyAreRepaired) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture before = draw();

    vehicle->scrape(ALONG_THE_DOORS);
    settle(*vehicle);
    const Picture scratched = draw();
    vehicle->repair();
    settle(*vehicle);

    EXPECT_GT(scratched.difference(before), 20000);
    EXPECT_EQ(draw().difference(before), 0);
}

TEST_F(VehicleKitIntegrationTest, HasRoomForNewScratchesWhereOthersAreRepaired) {
    constexpr std::size_t MOST_SCRAPED = 16;
    const std::unique_ptr<VehicleKit> kit =
        VehicleKit::create(*m_renderer, *m_scene, Render::QualityTier::HIGH, MOST_SCRAPED + 1);
    ASSERT_NE(kit, nullptr);
    std::vector<std::unique_ptr<Vehicle>> others;
    for (std::size_t index = 0; index < MOST_SCRAPED; ++index) {
        others.push_back(kit->vehicle(painted(RED)));
        ASSERT_NE(others.back(), nullptr);
        others.back()->scrape(ALONG_THE_DOORS);
        settle(*others.back(), OUT_OF_SIGHT);
    }
    const auto vehicle = kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture before = draw();

    others.front()->repair();
    settle(*others.front(), OUT_OF_SIGHT);
    vehicle->scrape(ALONG_THE_DOORS);
    settle(*vehicle);

    EXPECT_GT(draw().difference(before), 20000);
}

TEST_F(VehicleKitIntegrationTest, OpensItsDoors) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture shut = draw();

    vehicle->open(Part::DOOR_FRONT_LEFT, 1.0f);
    settle(*vehicle);
    const Picture open = draw();
    vehicle->open(Part::DOOR_FRONT_LEFT, 0.0f);
    settle(*vehicle);

    EXPECT_GT(open.difference(shut), 20000);
    EXPECT_EQ(draw().difference(shut), 0);
}

TEST_F(VehicleKitIntegrationTest, TellsWhereItsPartsAre) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    EXPECT_EQ(vehicle->placeOf(Part::DOOR_FRONT_LEFT), Junk::Core::Transform{});

    vehicle->open(Part::DOOR_FRONT_LEFT, 1.0f);
    settle(*vehicle);
    const Junk::Core::Vec3 hinge = vehicle->rig()[Part::DOOR_FRONT_LEFT].m_pivot;
    const Junk::Core::Vec3 edge = hinge - Junk::Core::Vec3{0.0f, 0.0f, 1.0f};
    const Junk::Core::Vec3 opened = transformPoint(vehicle->placeOf(Part::DOOR_FRONT_LEFT), edge);
    EXPECT_GT(opened.x, edge.x + 0.7f);
}

TEST_F(VehicleKitIntegrationTest, PutsATornPartWhereItLies) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture whole = draw();

    vehicle->takeOff(Part::DOOR_FRONT_LEFT);
    vehicle->placeOff(Part::DOOR_FRONT_LEFT, {.translation = {0.0f, 50.0f, 0.0f}});
    settle(*vehicle);

    EXPECT_TRUE(vehicle->isOff(Part::DOOR_FRONT_LEFT));
    EXPECT_GT(draw().difference(whole), 20000);
    vehicle->repair();
    EXPECT_FALSE(vehicle->isOff(Part::DOOR_FRONT_LEFT));
    settle(*vehicle);
    EXPECT_EQ(draw().difference(whole), 0);
}

TEST_F(VehicleKitIntegrationTest, TakesTheMirrorAlongWithItsDoor) {
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    vehicle->takeOff(Part::DOOR_FRONT_LEFT);
    vehicle->placeOff(Part::DOOR_FRONT_LEFT, {.translation = {0.0f, 50.0f, 0.0f}});
    settle(*vehicle);
    const Picture withoutDoor = draw();

    vehicle->takeOff(Part::MIRROR_LEFT);
    vehicle->placeOff(Part::MIRROR_LEFT, {.translation = {0.0f, 50.0f, 0.0f}});
    settle(*vehicle);
    EXPECT_EQ(draw().difference(withoutDoor), 0);

    vehicle->repair();
    vehicle->takeOff(Part::MIRROR_LEFT);
    vehicle->placeOff(Part::MIRROR_LEFT, {.translation = {0.0f, 50.0f, 0.0f}});
    settle(*vehicle);
    const Picture withoutMirror = draw();
    vehicle->repair();
    settle(*vehicle);
    EXPECT_GT(draw().difference(withoutMirror), 500);
}

TEST_F(VehicleKitIntegrationTest, LightsItsLamps) {
    ASSERT_TRUE(m_showroom->show(Setting::NIGHT));
    const auto vehicle = m_kit->vehicle(painted(RED));
    ASSERT_NE(vehicle, nullptr);
    settle(*vehicle);
    const Picture dark = draw();

    vehicle->setLights({.m_head = 1.0f, .m_brake = true, .m_castsBeam = true});
    settle(*vehicle);

    EXPECT_GT(draw().brightness(), dark.brightness() + 2000);
}

TEST_F(VehicleKitIntegrationTest, ShowsAPartOfTheGamesOwn) {
    VehicleRecipe recipe = painted(RED);
    recipe.m_ownParts[0] = {.m_name = "sign", .m_mount = Mount::ROOF};
    const auto without = m_kit->vehicle(recipe);
    ASSERT_NE(without, nullptr);
    settle(*without);
    const Picture before = draw();
    ShapeMesh sign;
    for (const Vec3 corner : {Vec3{0.0f, 0.0f, 0.6f}, {0.0f, 0.0f, -0.6f}, {0.0f, 0.7f, 0.0f}}) {
        sign.m_indices.push_back(static_cast<std::uint32_t>(sign.m_vertices.size()));
        sign.m_vertices.push_back(
            {.m_position = corner, .m_normal = {1.0f, 0.0f, 0.0f}, .m_finish = Finish::OWN, .m_colour = 0x00FF00});
    }

    m_kit->addPart("sign", sign);
    ASSERT_TRUE(without->show(recipe));
    const auto with = m_kit->vehicle(recipe);
    ASSERT_NE(with, nullptr);
    settle(*with);
    settle(*without, 500.0f);

    EXPECT_GT(draw().difference(before), 20000);
}

TEST_F(VehicleKitIntegrationTest, HoldsAsManyVehiclesAsItWasMadeFor) {
    std::vector<std::unique_ptr<Vehicle>> vehicles;
    for (std::uint32_t index = 0; index < CAPACITY; ++index) {
        vehicles.push_back(m_kit->vehicle(painted(RED)));
        ASSERT_NE(vehicles.back(), nullptr);
    }
    EXPECT_EQ(m_kit->vehicle(painted(RED)), nullptr);

    vehicles.pop_back();

    EXPECT_NE(m_kit->vehicle(painted(RED)), nullptr);
}

TEST_F(VehicleKitIntegrationTest, LeavesNothingBehind) {
    const Picture empty = draw();
    {
        const auto vehicle = m_kit->vehicle(painted(RED));
        ASSERT_NE(vehicle, nullptr);
        settle(*vehicle);
        EXPECT_GT(draw().difference(empty), 100000);
    }

    EXPECT_EQ(draw().difference(empty), 0);
    EXPECT_EQ(m_kit->shapeCount(), 0u);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
