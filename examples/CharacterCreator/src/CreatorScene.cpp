#include "CreatorScene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include <variant>

#include "Junk/Core/Log.h"
#include "Junk/Platform/Event.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Rhi/SwapchainInterface.h"
#include "Junk/Runtime/SceneContext.h"
#include "MakersDozen/Creator/HairSmoothing.h"

namespace MakersDozen::CharacterCreator {

namespace {

namespace Render = Junk::Render;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Runtime::SceneContext;

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::string_view TITLE = "Character Creator";
constexpr std::string_view BODY_FILE = "body.mdca";
constexpr std::string_view MOTION_FILE = "motion.mdca";
constexpr std::uint32_t MOST_ENTITIES = 1024;
constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 900;
constexpr float TEMPLATE_EYE_RADIUS = 0.0128f;
constexpr float REFINE_AFTER_SECONDS = 0.18f;
/// The detail from which the shadow map is large, and its two sizes.
constexpr float SHARP_SHADOWS_FROM = 0.7f;
constexpr std::uint32_t FEW_SHADOW_TEXELS = 1024;
constexpr std::uint32_t MANY_SHADOW_TEXELS = 2048;
constexpr float LONGEST_STEP = 0.1f;
/// How long a frame starts to decode files that have arrived.
constexpr std::chrono::milliseconds READING_PER_FRAME{4};
constexpr float TURN_PER_PIXEL = 0.007f;
constexpr float RISE_PER_PIXEL = 0.004f;
constexpr float ZOOM_PER_NOTCH = 0.10f;
constexpr float EXPOSURE = 0.86f;

}  // namespace

CreatorScene::CreatorScene(std::unique_ptr<CreatorPortInterface> port) : m_port(std::move(port)) {
}

std::unique_ptr<CreatorScene> CreatorScene::create(Junk::Runtime::MainSceneSetup& setup) {
    std::unique_ptr<CreatorPortInterface> port = createPort(setup.m_arguments);
    if (port == nullptr) {
        return nullptr;
    }
    setup.m_config.m_platform.m_title = TITLE;
    setup.m_config.m_platform.m_width = WIDTH;
    setup.m_config.m_platform.m_height = HEIGHT;
    return std::unique_ptr<CreatorScene>(new CreatorScene(std::move(port)));
}

void CreatorScene::fail(std::string_view reason) {
    JUNK_LOG_ERROR(TAG, "creatorFailed: reason=", reason);
    m_failed = true;
    m_port->report("failed", reason);
}

void CreatorScene::onLoad(SceneContext&) {
    m_awaited = {std::string(BODY_FILE), std::string(MOTION_FILE)};
    for (const std::string& name : m_awaited) {
        m_port->request(name);
    }
}

std::unique_ptr<Creator::ArrayFile> CreatorScene::takeArrays(std::string_view name) {
    RequestedFile file = m_port->take(name);
    if (file.m_state == FileState::PENDING) {
        return nullptr;
    }
    std::unique_ptr<Creator::ArrayFile> arrays =
        file.m_state == FileState::READY ? Creator::ArrayFile::create(std::move(file.m_bytes)) : nullptr;
    if (arrays == nullptr) {
        fail(name);
    }
    return arrays;
}

Junk::Runtime::LoadProgress CreatorScene::onLoadUpdate(SceneContext& context) {
    if (m_failed) {
        return {.m_loaded = 1, .m_total = 1};
    }
    if (m_bodyFile == nullptr) {
        m_bodyFile = takeArrays(BODY_FILE);
    }
    if (m_motionFile == nullptr) {
        m_motionFile = takeArrays(MOTION_FILE);
    }
    const std::uint64_t loaded = (m_bodyFile != nullptr ? 1u : 0u) + (m_motionFile != nullptr ? 1u : 0u);
    if (loaded == 2 && m_model == nullptr && (!createRenderer(context) || !createCharacter())) {
        fail("graphics");
    }
    return {.m_loaded = m_model == nullptr ? loaded : 3u, .m_total = 3};
}

bool CreatorScene::createRenderer(SceneContext& context) {
    Junk::Rhi::RenderContext* graphics = context.renderContext();
    if (graphics == nullptr) {
        return false;
    }
    const std::vector<Render::MaterialShaderSource> sources = Creator::shaderSources();
    m_library = Render::MaterialShaderLibrary::create(sources);
    Render::ForwardRendererConfig config{
        .m_colorFormat = graphics->swapchain()->format(),
        .m_clearColor = {.m_red = 0.02f, .m_green = 0.02f, .m_blue = 0.025f, .m_alpha = 0.0f},
        .m_exposure = EXPOSURE,
        .m_toneMapping = Render::ToneMapping::ACES_FITTED,
        .m_sampleCount = 4};
    m_renderer = Render::ForwardRenderer::create(graphics->device(), config);
    if (m_renderer == nullptr) {
        config.m_sampleCount = 1;
        m_renderer = Render::ForwardRenderer::create(graphics->device(), config);
    }
    m_graph = Render::SceneGraph::create(MOST_ENTITIES);
    std::vector<std::shared_ptr<Render::PostProcessorInterface>> processors{Creator::HairSmoothing::create()};
    m_postProcess = Render::PostProcessChain::create(
        graphics->device(), {.m_colorFormat = config.m_colorFormat}, std::move(processors));
    if (m_postProcess == nullptr || m_library == nullptr || m_renderer == nullptr || m_graph == nullptr) {
        return false;
    }
    const std::optional<Render::Entity> camera = m_graph->createEntity({}, {});
    m_cameraEntity = camera.value_or(Render::Entity{});
    m_studio = Creator::Studio::create(*m_renderer, *m_library, *m_graph, {});
    return camera.has_value() && m_studio != nullptr;
}

bool CreatorScene::createCharacter() {
    m_space = Creator::BodySpace::create(*m_bodyFile);
    if (m_space == nullptr) {
        return false;
    }
    m_motions = Creator::MotionLibrary::create(*m_motionFile, m_space->jointParents().size());
    if (m_motions == nullptr) {
        return false;
    }
    m_animator = Creator::Animator::create(*m_space, *m_motions);
    m_model = Creator::CharacterModel::create(*m_renderer, *m_library, *m_graph, *m_bodyFile, *m_space);
    const std::optional<std::size_t> left = m_space->findJoint("foot.L");
    const std::optional<std::size_t> right = m_space->findJoint("foot.R");
    if (m_animator == nullptr || m_model == nullptr || !left.has_value() || !right.has_value()) {
        return false;
    }
    m_feet = {*left, *right};
    m_awaited.clear();
    return true;
}

void CreatorScene::onEnter(SceneContext&) {
    if (!m_failed) {
        m_port->report("entered", "");
    }
}

void CreatorScene::changeFace(std::string_view name, float amount) {
    using Face = Creator::Expression;
    constexpr std::array<std::pair<std::string_view, float Face::*>, 5> PARTS{{
        {"smile", &Face::m_smile},
        {"browRaise", &Face::m_browRaise},
        {"browFurrow", &Face::m_browFurrow},
        {"squint", &Face::m_squint},
        {"jawOpen", &Face::m_jawOpen},
    }};
    const auto part = std::ranges::find(PARTS, name, &std::pair<std::string_view, float Face::*>::first);
    if (part != PARTS.end()) {
        m_expression.*(part->second) = std::clamp(amount, 0.0f, 1.0f);
        m_animator->setExpression(m_expression);
    }
}

void CreatorScene::playClip(std::string_view name, bool loops) {
    const std::optional<std::size_t> clip = m_motions->findClip(name);
    if (clip.has_value()) {
        m_animator->play(*clip, loops);
    }
}

void CreatorScene::obey(SceneContext& context, const CreatorCommand& command) {
    const auto number = [&](std::size_t index) { return static_cast<float>(command.m_numbers[index]); };
    switch (command.m_verb) {
        case CommandVerb::SET:
            if (!Creator::setRecipeValue(m_recipe, command.m_name, command.m_numbers[0])) {
                JUNK_LOG_WARN(TAG, "setRejected: name=", command.m_name);
            }
            break;
        case CommandVerb::FACE:
            changeFace(command.m_name, number(0));
            break;
        case CommandVerb::LOOP:
            playClip(command.m_name, true);
            break;
        case CommandVerb::PLAY:
            playClip(command.m_name, false);
            break;
        case CommandVerb::VIEW:
            if (const std::optional<PortraitView> view = portraitView(command.m_name); view.has_value()) {
                m_camera.frame(*view);
            }
            break;
        case CommandVerb::ORBIT:
            m_camera.orbit(number(0), number(1));
            break;
        case CommandVerb::ZOOM:
            m_camera.zoom(number(0));
            break;
        case CommandVerb::PAN:
            m_camera.pan(number(0), number(1));
            break;
        case CommandVerb::SPIN:
            m_spin = number(0);
            break;
        case CommandVerb::AREA:
            m_area = {.m_left = number(0), .m_top = number(1), .m_right = number(2), .m_bottom = number(3)};
            break;
        case CommandVerb::DETAIL:
            m_hairShare = std::clamp(number(0), 0.05f, 1.0f);
            m_studio->setShadowTexels(m_hairShare < SHARP_SHADOWS_FROM ? FEW_SHADOW_TEXELS : MANY_SHADOW_TEXELS);
            break;
        case CommandVerb::PAUSE:
            m_animator->setPaused(number(0) != 0.0f);
            break;
        case CommandVerb::QUIT:
            context.requestQuit();
            break;
    }
}

void CreatorScene::drag(const Junk::Runtime::FrameUpdate& update) {
    for (const Junk::Platform::Event& event : update.m_events) {
        if (const auto* button = std::get_if<Junk::Platform::MouseButtonEvent>(&event)) {
            m_dragFrom = button->m_pressed ? std::optional(Vec2{button->m_x, button->m_y}) : std::nullopt;
            m_dragPans = button->m_button != Junk::Platform::MouseButton::LEFT;
        } else if (const auto* move = std::get_if<Junk::Platform::MouseMoveEvent>(&event)) {
            if (m_dragFrom.has_value()) {
                const Vec2 moved{move->m_x - m_dragFrom->x, move->m_y - m_dragFrom->y};
                if (m_dragPans) {
                    m_camera.pan(moved.x / static_cast<float>(HEIGHT), -moved.y / static_cast<float>(HEIGHT));
                } else {
                    m_camera.orbit(-moved.x * TURN_PER_PIXEL, moved.y * RISE_PER_PIXEL);
                }
                m_dragFrom = Vec2{move->m_x, move->m_y};
            }
        } else if (const auto* wheel = std::get_if<Junk::Platform::MouseWheelEvent>(&event)) {
            m_camera.zoom(std::exp(-wheel->m_deltaY * ZOOM_PER_NOTCH));
        }
    }
}

void CreatorScene::fetchFiles() {
    for (const std::string& name : m_model->missingFiles(m_recipe)) {
        if (std::ranges::find(m_awaited, name) == m_awaited.end()) {
            m_awaited.push_back(name);
            m_port->request(name);
        }
    }
    const auto start = std::chrono::steady_clock::now();
    std::erase_if(m_awaited, [&](const std::string& name) {
        if (std::chrono::steady_clock::now() - start > READING_PER_FRAME) {
            return false;
        }
        RequestedFile file = m_port->take(name);
        if (file.m_state == FileState::PENDING) {
            return false;
        }
        if (file.m_state == FileState::MISSING || !m_model->addFile(name, std::move(file.m_bytes))) {
            fail(name);
        }
        return true;
    });
}

void CreatorScene::showCharacter() {
    const bool first = !m_shown.has_value();
    const bool newHair = !first && m_shown->m_hairStyle != m_recipe.m_hairStyle;
    if (!m_model->show(m_recipe)) {
        fail("character");
        return;
    }
    m_shown = m_recipe;
    m_animator->setBody(m_model->body(), m_model->soles(), m_model->wornClothes());
    m_stillSeconds = newHair ? REFINE_AFTER_SECONDS : 0.0f;
    m_refines = true;
    if (first) {
        m_camera.advance(-1.0f);
        m_port->report("ready", "");
    }
}

void CreatorScene::showRecipe(float seconds) {
    if (m_shown != m_recipe) {
        fetchFiles();
        if (m_failed) {
            return;
        }
        if (m_model->missingFiles(m_recipe).empty()) {
            showCharacter();
            return;
        }
    }
    m_stillSeconds += seconds;
    if (m_refines && m_stillSeconds >= REFINE_AFTER_SECONDS) {
        m_refines = m_model->refine();
        if (!m_refines) {
            const Creator::ModelTimings& timings = m_model->timings();
            JUNK_LOG_INFO(
                TAG,
                "characterShown: triangles=",
                m_model->triangleCount(),
                ", bodyMs=",
                timings.m_body,
                ", hairMs=",
                timings.m_hair,
                ", skinMs=",
                timings.m_skin);
        }
    }
}

void CreatorScene::frameCharacter(float seconds) {
    const Creator::BodyShape& body = m_model->body();
    m_camera.setSitter(
        {.m_eyes = (body.m_eyes[0].m_centre + body.m_eyes[1].m_centre) * 0.5f,
         .m_height = body.m_height,
         .m_headScale = body.m_eyes[0].m_radius / TEMPLATE_EYE_RADIUS});
    m_camera.orbit(m_spin * seconds, 0.0f);
    m_camera.advance(seconds);
    const Junk::Core::Transform stand = m_camera.transform();
    m_graph->setLocalTransform(m_cameraEntity, stand);
    static_cast<void>(m_graph->setComponent(m_cameraEntity, m_camera.lens()));
    m_animator->setViewer(stand.translation);
}

void CreatorScene::onUpdate(SceneContext& context, const Junk::Runtime::FrameUpdate& update) {
    if (m_failed) {
        return;
    }
    while (const std::optional<std::string> line = m_port->nextCommand()) {
        const std::optional<CreatorCommand> command = parseCommand(*line);
        if (command.has_value()) {
            obey(context, *command);
        } else {
            JUNK_LOG_WARN(TAG, "commandRejected: line=", *line);
        }
    }
    drag(update);
    const float seconds = std::clamp(update.deltaSeconds(), 0.0f, LONGEST_STEP);
    showRecipe(seconds);
    if (m_failed || !m_shown.has_value()) {
        return;
    }
    frameCharacter(seconds);
    m_animator->advance(seconds);
    m_model->pose(*m_animator, seconds);
    std::array<Vec3, 2> feet{};
    for (std::size_t side = 0; side < feet.size(); ++side) {
        feet[side] = m_animator->globals()[m_feet[side]].translation;
        feet[side].y -= m_model->body().m_joints[m_feet[side]].y;
        feet[side].z += 0.05f;
    }
    m_studio->setFeet(feet);
    m_studio->turn(m_camera.yaw(), m_camera.distance());
}

void CreatorScene::onRender(SceneContext&, const Junk::Runtime::RenderFrame& frame) {
    if (m_failed || !m_shown.has_value() || frame.m_target.isNull()) {
        return;
    }
    const Junk::Platform::SurfaceSize size = frame.logicalSize();
    const auto pixels = static_cast<float>(size.m_height);
    m_camera.setPicture(static_cast<float>(size.m_width) / pixels, m_area);
    const float slope = std::tan(m_camera.lens().verticalFovRadians * 0.5f);
    m_model->setDetail(
        {.m_hair = m_hairShare, .m_pixelsPerMetre = pixels / (2.0f * slope), .m_distance = m_camera.distance()});
    m_graph->updateWorldMatrices();
    const Render::PostProcessTargetResult picture = m_postProcess->begin(
        {.m_view = frame.m_target,
         .m_width = frame.m_targetSize.m_width,
         .m_height = frame.m_targetSize.m_height,
         .m_transform = frame.m_targetTransform});
    if (!picture) {
        JUNK_LOG_ERROR(TAG, "renderFailed: step=begin, error=", static_cast<int>(picture.error()));
        return;
    }
    const Render::RenderResult rendered = m_renderer->render(*m_graph, m_cameraEntity, picture.value());
    if (!rendered) {
        JUNK_LOG_ERROR(TAG, "renderFailed: step=scene, error=", static_cast<int>(rendered.error()));
    }
    if (const Render::PostProcessResult smoothed = m_postProcess->end(); !smoothed) {
        JUNK_LOG_ERROR(TAG, "renderFailed: step=postProcess, error=", static_cast<int>(smoothed.error()));
    }
}

void CreatorScene::onExit(SceneContext&) {
}

void CreatorScene::onUnload(SceneContext&) {
    m_model.reset();
    m_animator.reset();
    m_studio.reset();
    m_graph.reset();
    m_postProcess.reset();
    m_renderer.reset();
}

}  // namespace MakersDozen::CharacterCreator
