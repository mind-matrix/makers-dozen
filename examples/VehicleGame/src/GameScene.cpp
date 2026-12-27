#include "GameScene.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

#include "Junk/Core/Log.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Platform/Event.h"
#include "Junk/Platform/Key.h"
#include "Junk/Render/Quality.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Rhi/SwapchainInterface.h"
#include "Junk/Runtime/Frame.h"
#include "Junk/Runtime/SceneContext.h"

namespace MakersDozen::VehicleGame {

namespace Render = Junk::Render;
using Junk::Core::Vec3;
using Junk::Runtime::FixedStepAccumulator;
using Junk::Runtime::SceneContext;

namespace {

constexpr std::string_view TAG = "VehicleGame";
constexpr std::uint32_t MOST_VEHICLES = Traffic::VEHICLES + 1;
constexpr std::uint32_t MOST_ENTITIES = MOST_VEHICLES * Vehicles::Vehicle::MOST_ENTITIES + 64;
constexpr std::uint32_t MOST_BODIES = 512;
constexpr float STEP = 1.0f / 60.0f;
constexpr float SHADOW_DISTANCE = 60.0f;
/// Vehicles change their level of detail at once: while they fade, those that are alike are not drawn together.
constexpr Render::LodSettings LEVELS{.m_fadeBand = 0.0f};

Vehicles::VehicleRecipe playerLook() {
    return {
        .m_body = Vehicles::BodyStyle::COUPE,
        .m_height = -0.4f,
        .m_frontBumper = Vehicles::Bumper::SPORT,
        .m_spoiler = Vehicles::Spoiler::WING,
        .m_exhaust = Vehicles::Exhaust::QUAD,
        .m_livery = Vehicles::Livery::STRIPES,
        .m_colour = 0xC8371F,
        .m_drive = Vehicles::Drive::ALL,
        .m_power = 0.8f,
        .m_grip = 0.6f};
}

bool isPressed(const Junk::Platform::Event& event, Junk::Platform::Key key) {
    const auto* const press = std::get_if<Junk::Platform::KeyEvent>(&event);
    return press != nullptr && press->m_key == key && press->m_pressed && !press->m_repeat;
}

}  // namespace

std::unique_ptr<GameScene> GameScene::create(Junk::Runtime::MainSceneSetup& setup) {
    setup.m_config.m_platform.m_title = "Vehicle Game";
    return std::unique_ptr<GameScene>(new GameScene());
}

void GameScene::onLoad(SceneContext& context) {
    m_isReady = createRenderer(context) && createRoad() && createPlayer();
    if (!m_isReady) {
        JUNK_LOG_ERROR(TAG, "loadFailed: reason=graphics");
    }
}

Junk::Runtime::LoadProgress GameScene::onLoadUpdate(SceneContext&) {
    return {};
}

bool GameScene::createRenderer(SceneContext& context) {
    Junk::Rhi::RenderContext* const graphics = context.renderContext();
    if (graphics == nullptr) {
        return false;
    }
    m_renderer = Render::ForwardRenderer::create(
        graphics->device(),
        {.m_colorFormat = graphics->swapchain()->format(),
         .m_toneMapping = Render::ToneMapping::ACES_FITTED,
         .m_sampleCount = 4});
    m_postProcess =
        Render::PostProcessChain::create(graphics->device(), {.m_colorFormat = graphics->swapchain()->format()}, {});
    m_graph = Render::SceneGraph::create(MOST_ENTITIES);
    if (m_renderer == nullptr || m_postProcess == nullptr || m_graph == nullptr ||
        !m_renderer->setLodSettings(LEVELS)) {
        return false;
    }
    const std::optional<Render::Entity> camera = m_graph->createEntity();
    m_cameraEntity = camera.value_or(Render::Entity{});
    return camera.has_value();
}

bool GameScene::createRoad() {
    m_world = Junk::Physics::PhysicsWorld::create({.m_maxBodies = MOST_BODIES});
    m_place = Vehicles::Showroom::create(
        *m_renderer, *m_graph, Vehicles::Setting::DAY, {.m_shadowDistance = SHADOW_DISTANCE});
    m_kit = Vehicles::VehicleKit::create(*m_renderer, *m_graph, Render::QualityTier::MEDIUM, MOST_VEHICLES);
    if (m_world == nullptr || m_place == nullptr || m_kit == nullptr) {
        return false;
    }
    m_road = Driving::Course::create(*m_renderer, *m_graph, *m_world);
    m_traffic = Traffic::create(*m_kit, *m_world);
    return m_road != nullptr && m_traffic != nullptr;
}

bool GameScene::createPlayer() {
    const std::optional<FixedStepAccumulator> steps = FixedStepAccumulator::create({});
    m_vehicle = m_kit->vehicle(playerLook());
    m_input = Driving::DriverInput::create();
    if (!steps.has_value() || m_vehicle == nullptr || m_input == nullptr) {
        return false;
    }
    m_steps = std::make_unique<FixedStepAccumulator>(*steps);
    m_player = Driving::DrivenVehicle::create(*m_world, *m_vehicle, {});
    return m_player != nullptr;
}

void GameScene::onEnter(SceneContext&) {
}

void GameScene::recover() {
    const Vec3 where = m_player->place().m_body.translation;
    m_player->reset({.translation = {0.0f, 0.0f, where.z}});
}

void GameScene::step(float seconds) {
    m_player->drive(m_input->controls(), seconds);
    m_traffic->drive(m_player->place().m_body.translation, seconds);
    m_world->step(seconds);
    m_player->advance(seconds);
    m_traffic->advance(seconds);
}

void GameScene::onUpdate(SceneContext& context, const Junk::Runtime::FrameUpdate& update) {
    if (!m_isReady) {
        return;
    }
    for (const Junk::Platform::Event& event : update.m_events) {
        if (isPressed(event, Junk::Platform::Key::ESCAPE)) {
            context.requestQuit();
        }
        if (isPressed(event, Junk::Platform::Key::R)) {
            recover();
        }
    }
    m_input->update(update.m_events);
    const Junk::Runtime::FixedStepPlan plan = m_steps->advance(update.m_delta);
    for (std::uint32_t index = 0; index < plan.m_steps; ++index) {
        step(STEP);
    }
    m_seconds = update.deltaSeconds();
    m_share = plan.m_alpha;
    const Junk::Core::Transform body = m_player->bodyAt(m_share);
    m_vehicle->setLights({.m_brake = m_input->controls().m_throttle * m_player->speed() < 0.0f});
    m_camera.follow(m_vehicle->frame(), body, m_player->velocity(), m_seconds);
    m_place->follow(body.translation);
}

void GameScene::onRender(SceneContext&, const Junk::Runtime::RenderFrame& frame) {
    if (!m_isReady || frame.m_target.isNull()) {
        return;
    }
    const Junk::Core::Transform stand = m_camera.transform();
    const Render::Camera lens = m_camera.lens();
    const float pixelsPerMetre =
        0.5f * static_cast<float>(frame.logicalSize().m_height) / std::tan(0.5f * lens.verticalFovRadians);
    m_graph->setLocalTransform(m_cameraEntity, stand);
    static_cast<void>(m_graph->setComponent(m_cameraEntity, lens));
    m_player->draw(m_seconds, stand.translation, pixelsPerMetre, m_share);
    m_traffic->draw(m_seconds, stand.translation, pixelsPerMetre, m_share);
    m_graph->updateWorldMatrices();
    const Render::PostProcessTargetResult picture = m_postProcess->begin(
        {.m_view = frame.m_target,
         .m_width = frame.m_targetSize.m_width,
         .m_height = frame.m_targetSize.m_height,
         .m_transform = frame.m_targetTransform});
    if (!picture || !m_renderer->render(*m_graph, m_cameraEntity, picture.value()) || !m_postProcess->end()) {
        JUNK_LOG_ERROR(TAG, "renderFailed: reason=device");
    }
}

void GameScene::onExit(SceneContext&) {
}

void GameScene::onUnload(SceneContext&) {
    m_player.reset();
    m_vehicle.reset();
    m_traffic.reset();
    m_road.reset();
    m_kit.reset();
    m_place.reset();
    m_world.reset();
    m_graph.reset();
    m_postProcess.reset();
    m_renderer.reset();
}

}  // namespace MakersDozen::VehicleGame
