#include "GameScene.h"

#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Runtime/Frame.h"
#include "Junk/Runtime/SceneContext.h"
#include "MakersDozen/Creator/HairSmoothing.h"

namespace MakersDozen::CharacterGame {
namespace {

namespace Render = Junk::Render;
using Creator::CharacterPlace;
using Junk::Core::Vec3;
using Junk::Runtime::SceneContext;

constexpr std::string_view TAG = "CharacterGame";
constexpr std::uint32_t MOST_ENTITIES = 2048;
constexpr float CIRCLE = 1.3f;
constexpr float FULL_TURN = 2.0f * std::numbers::pi_v<float>;
constexpr CharacterPlace GREETER{.m_position = {0.9f, 0.0f, -1.9f}, .m_heading = -0.35f, .m_onTheSpot = false};
/// How near someone must come for a wave, in metres.
constexpr float NEAR = 1.7f;

Creator::CharacterRecipe walkerLook() {
    return {
        .m_gender = 1.0f,
        .m_ageYears = 27.0f,
        .m_heightCentimetres = 171.0f,
        .m_hairStyle = Creator::HairStyle::WAVY,
        .m_beardStyle = Creator::BeardStyle::SHAVEN,
        .m_top = Creator::TopGarment::BLOUSE,
        .m_bottom = Creator::BottomGarment::SKIRT};
}

Creator::CharacterRecipe greeterLook() {
    return {.m_ageYears = 41.0f, .m_heightCentimetres = 186.0f, .m_african = 1.0f, .m_caucasian = 0.0f};
}

/// Where the walker is when it has come `around` its circle: on the edge, looking where it goes.
CharacterPlace onCircle(float around) {
    return {
        .m_position = Vec3{std::sin(around), 0.0f, std::cos(around)} * CIRCLE,
        .m_heading = around + FULL_TURN / 4.0f,
        .m_onTheSpot = false};
}

}  // namespace

std::unique_ptr<GameScene> GameScene::create(Junk::Runtime::MainSceneSetup& setup) {
    setup.m_config.m_platform.m_title = "Character Game";
    return std::unique_ptr<GameScene>(new GameScene());
}

void GameScene::onLoad(SceneContext& context) {
    m_isReady = createRenderer(context) && createCharacters();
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
         .m_clearColor = {.m_red = 0.36f, .m_green = 0.47f, .m_blue = 0.60f},
         .m_toneMapping = Render::ToneMapping::ACES_FITTED,
         .m_sampleCount = 4});
    m_postProcess = Render::PostProcessChain::create(
        graphics->device(), {.m_colorFormat = graphics->swapchain()->format()}, {Creator::HairSmoothing::create()});
    m_graph = Render::SceneGraph::create(MOST_ENTITIES);
    if (m_renderer == nullptr || m_postProcess == nullptr || m_graph == nullptr) {
        return false;
    }
    m_stage = Stage::create(graphics->device(), *m_renderer, *m_graph);
    return m_stage != nullptr;
}

bool GameScene::createCharacters() {
    const Creator::FileReader files = Creator::readerOf(MD_CREATOR_DATA);
    m_kit = Creator::CharacterKit::create(*m_renderer, *m_graph, files, Render::QualityTier::MEDIUM);
    m_world = Junk::Physics::PhysicsWorld::create();
    if (m_kit == nullptr || m_world == nullptr || !Stage::build(*m_world)) {
        return false;
    }
    m_walker = m_kit->character(walkerLook());
    m_greeter = m_kit->character(greeterLook());
    m_player = Player::create(*m_kit, *m_world, files);
    if (m_walker == nullptr || m_greeter == nullptr || m_player == nullptr) {
        return false;
    }
    m_walker->play("walk");
    m_greeter->play("idle");
    return true;
}

void GameScene::onEnter(SceneContext&) {
}

void GameScene::onUpdate(SceneContext&, const Junk::Runtime::FrameUpdate& update) {
    if (m_isReady) {
        m_player->update(update.deltaSeconds(), update.m_events, Stage::viewer(), Stage::heading(), m_pixelsPerMetre);
        walk(update.deltaSeconds());
        greet(update.deltaSeconds());
    }
}

void GameScene::walk(float seconds) {
    m_around = std::fmod(m_around + m_walker->animator().speed() * seconds / CIRCLE, FULL_TURN);
    m_walker->update(seconds, onCircle(m_around), Stage::viewer(), m_pixelsPerMetre);
}

void GameScene::greet(float seconds) {
    const auto isNearTo = [](const Vec3& place) { return length(place - GREETER.m_position) < NEAR; };
    const bool isNear = isNearTo(onCircle(m_around).m_position) || isNearTo(m_player->position());
    if (isNear && !m_hasGreeted) {
        m_greeter->playOnce("wave");
    }
    m_hasGreeted = isNear;
    m_greeter->update(seconds, GREETER, Stage::viewer(), m_pixelsPerMetre);
}

void GameScene::onRender(SceneContext&, const Junk::Runtime::RenderFrame& frame) {
    if (!m_isReady || frame.m_target.isNull()) {
        return;
    }
    m_pixelsPerMetre = Stage::pixelsPerMetre(static_cast<float>(frame.logicalSize().m_height));
    m_graph->updateWorldMatrices();
    const Render::PostProcessTargetResult picture = m_postProcess->begin(
        {.m_view = frame.m_target,
         .m_width = frame.m_targetSize.m_width,
         .m_height = frame.m_targetSize.m_height,
         .m_transform = frame.m_targetTransform});
    if (!picture || !m_renderer->render(*m_graph, m_stage->camera(), picture.value()) || !m_postProcess->end()) {
        JUNK_LOG_ERROR(TAG, "renderFailed: reason=device");
    }
}

void GameScene::onExit(SceneContext&) {
}

void GameScene::onUnload(SceneContext&) {
    m_player.reset();
    m_world.reset();
    m_greeter.reset();
    m_walker.reset();
    m_kit.reset();
    m_stage.reset();
    m_graph.reset();
    m_postProcess.reset();
    m_renderer.reset();
}

}  // namespace MakersDozen::CharacterGame
