#include "CreatorScene.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "Junk/Core/Log.h"
#include "Junk/Platform/Event.h"
#include "Junk/Platform/PowerStatus.h"
#include "Junk/Platform/SystemMemory.h"
#include "Junk/Render/Quality.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Rhi/SwapchainInterface.h"
#include "Junk/Runtime/DynamicResolution.h"
#include "Junk/Runtime/SceneContext.h"
#include "Junk/Upscale/Upscale.h"
#include "MakersDozen/Creator/HairSmoothing.h"
#include "RandomVehicle.h"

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
/// What the test ground needs: the motion on foot, and how hands hold things.
constexpr std::array<std::string_view, 2> TEST_FILES{"roaming.mdca", "holds.mdca"};
constexpr std::uint32_t MOST_ENTITIES = 1024;
constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 900;
constexpr float TEMPLATE_EYE_RADIUS = 0.0128f;
constexpr float REFINE_AFTER_SECONDS = 0.18f;
constexpr std::string_view QUALITY_OPTION = "--quality";
constexpr std::string_view AT_MOST_OPTION = "--at-most";
/// How much memory a device must have, when it tells, to be of any tier but the lowest.
constexpr std::uint64_t ENOUGH_MEMORY = 3ULL * 1024ULL * 1024ULL * 1024ULL;
/// The level of quality to start at, and the one from which on the shadow map is as large as the tier has it.
constexpr std::size_t FIRST_QUALITY = 3;
constexpr std::size_t SHARP_SHADOWS_FROM = 3;
constexpr std::uint32_t FEW_SHADOW_TEXELS = 1024;
/// The share of the strands of hair that a device of the lowest tier draws at most.
constexpr float LEAN_HAIR = 0.5f;
/// How strongly a picture drawn smaller than it is shown is sharpened, from 0 to 1. The lowest tier does without, which
/// saves it four of five reads for every pixel shown.
constexpr float SHARPNESS = 0.35f;
/// How often the heat of the device is read, in seconds.
constexpr float COOL_CHECK_SECONDS = 2.0f;
constexpr float LONGEST_STEP = 0.1f;
constexpr std::string_view BLANK_FILE = "export/template.blend";
constexpr std::string_view LICENCES_FILE = "export/licences.txt";
/// The longest frame that counts for how long the next goes on exporting, in seconds.
constexpr float LONGEST_FRAME = 1.0f;
/// How long a frame goes on exporting at least, in seconds, and which share of the time it takes where pictures are
/// slow.
constexpr float LEAST_EXPORTING = 0.024f;
constexpr float EXPORTING_SHARE = 0.5f;
/// How long a frame starts to decode files that have arrived.
constexpr std::chrono::milliseconds READING_PER_FRAME{4};
constexpr float TURN_PER_PIXEL = 0.007f;
constexpr float RISE_PER_PIXEL = 0.004f;
constexpr float ZOOM_PER_NOTCH = 0.10f;
constexpr float EXPOSURE = 0.86f;

/// The style of vehicle a command names by `number`.
[[nodiscard]] Vehicles::BodyStyle vehicleStyle(float number) {
    constexpr auto MOST = static_cast<float>(static_cast<std::uint32_t>(Vehicles::BodyStyle::COUNT) - 1);
    return static_cast<Vehicles::BodyStyle>(static_cast<std::uint32_t>(std::clamp(number, 0.0f, MOST)));
}

/// The level of quality a command names by `number`.
[[nodiscard]] std::size_t levelOf(float number) {
    return static_cast<std::size_t>(std::clamp(number, 0.0f, static_cast<float>(QualityKeeper::LEVELS - 1)));
}

}  // namespace

CreatorScene::CreatorScene(std::unique_ptr<CreatorPortInterface> port, const TierChoice& choice) :
        m_port(std::move(port)), m_tierChoice(choice), m_quality(FIRST_QUALITY) {
}

std::optional<CreatorScene::TierChoice> CreatorScene::readTiers(std::vector<std::string_view>& arguments) {
    TierChoice choice;
    for (const auto& [name, tier] : {std::pair(QUALITY_OPTION, &choice.m_exact), {AT_MOST_OPTION, &choice.m_most}}) {
        const auto option = std::ranges::find(arguments, name);
        if (option == arguments.end()) {
            continue;
        }
        *tier = option + 1 == arguments.end() ? std::nullopt : Render::parseQualityTier(option[1]);
        if (!tier->has_value()) {
            JUNK_LOG_ERROR(TAG, "optionsRejected: option=", name, ", usage=", name, " <low|medium|high>");
            return std::nullopt;
        }
        arguments.erase(option, option + 2);
    }
    return choice;
}

std::unique_ptr<CreatorScene> CreatorScene::create(Junk::Runtime::MainSceneSetup& setup) {
    std::vector<std::string_view> arguments(setup.m_arguments.begin(), setup.m_arguments.end());
    const std::optional<TierChoice> choice = readTiers(arguments);
    if (!choice.has_value()) {
        return nullptr;
    }
    std::unique_ptr<CreatorPortInterface> port = createPort(arguments);
    if (port == nullptr) {
        return nullptr;
    }
    setup.m_config.m_platform.m_title = TITLE;
    setup.m_config.m_platform.m_width = WIDTH;
    setup.m_config.m_platform.m_height = HEIGHT;
    return std::unique_ptr<CreatorScene>(new CreatorScene(std::move(port), *choice));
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
    if (loaded == 2 && m_model == nullptr && (!createMotions() || !createRenderer(context) || !createCharacter())) {
        fail("graphics");
    }
    return {.m_loaded = m_model == nullptr ? loaded : 3u, .m_total = 3};
}

void CreatorScene::describeDevice(SceneContext& context) {
    const Junk::Platform::SurfaceSize screen = context.platform().surfaceSize();
    const Render::DeviceDescription device = Render::describeDevice(
        context.renderContext()->device().info(), Junk::Platform::systemMemoryBytes(), screen.m_width, screen.m_height);
    const bool isCramped = device.m_memoryBytes > 0 && device.m_memoryBytes < ENOUGH_MEMORY;
    m_ownTier =
        isCramped ? Render::QualityTier::LOW : Render::chooseQualityTier(device, Render::defaultDeviceTierTable());
    JUNK_LOG_INFO(
        TAG,
        "deviceDescribed: tier=",
        Render::qualityTierName(m_ownTier),
        ", gpu=",
        device.m_gpu,
        ", vendor=",
        device.m_vendor,
        ", memoryBytes=",
        device.m_memoryBytes);
}

Render::QualityTier CreatorScene::wantedTier() const noexcept {
    return m_tierChoice.m_exact.value_or(std::min(m_ownTier, m_tierChoice.m_most.value_or(m_ownTier)));
}

bool CreatorScene::createRenderer(SceneContext& context) {
    Junk::Rhi::RenderContext* graphics = context.renderContext();
    if (graphics == nullptr) {
        return false;
    }
    describeDevice(context);
    m_tier = wantedTier();
    m_port->report("tier", Render::qualityTierName(m_tier));
    const std::vector<Render::MaterialShaderSource> sources = Creator::shaderSources();
    m_library = Render::MaterialShaderLibrary::create(sources);
    Render::ForwardRendererConfig config{
        .m_colorFormat = graphics->swapchain()->format(),
        .m_clearColor = {.m_red = 0.02f, .m_green = 0.02f, .m_blue = 0.025f},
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
        graphics->device(),
        {.m_colorFormat = config.m_colorFormat,
         .m_upscaler = Junk::Upscale::UpscalePostProcessor::create(
             {.m_sharpness = m_tier == Render::QualityTier::LOW ? 0.0f : SHARPNESS})},
        std::move(processors));
    if (m_postProcess == nullptr || m_library == nullptr || m_renderer == nullptr || m_graph == nullptr) {
        return false;
    }
    const std::optional<Render::Entity> camera = m_graph->createEntity({}, {});
    m_cameraEntity = camera.value_or(Render::Entity{});
    return camera.has_value() && createStudio();
}

bool CreatorScene::createStudio() {
    m_renderer->setExposure(EXPOSURE);
    m_studio = Creator::Studio::create(*m_renderer, *m_library, *m_graph, {});
    if (m_studio == nullptr) {
        return false;
    }
    applyQuality();
    return true;
}

std::optional<bool> CreatorScene::prepareTest() {
    if (m_roaming != nullptr && m_figure != nullptr) {
        return true;
    }
    for (std::size_t index = 0; index < TEST_FILES.size(); ++index) {
        if (m_testFiles[index] == nullptr) {
            m_port->request(TEST_FILES[index]);
            RequestedFile file = m_port->take(TEST_FILES[index]);
            if (file.m_state == FileState::PENDING) {
                continue;
            }
            m_testFiles[index] =
                file.m_state == FileState::READY ? Creator::ArrayFile::create(std::move(file.m_bytes)) : nullptr;
            if (m_testFiles[index] == nullptr) {
                return false;
            }
        }
    }
    if (std::ranges::any_of(m_testFiles, [](const auto& arrays) { return arrays == nullptr; })) {
        return std::nullopt;
    }
    m_roaming = Roaming::RoamingMotion::create(*m_testFiles[0], *m_space, *m_motions);
    m_figure = Riding::RiderFigure::create(*m_space, *m_motions, *m_testFiles[1]);
    m_testFiles = {};
    return m_roaming != nullptr && m_figure != nullptr;
}

void CreatorScene::keepPlace() {
    if (m_wantsTest == (m_test != nullptr) || !m_shown.has_value() || m_export != nullptr) {
        return;
    }
    if (!m_wantsTest) {
        m_test.reset();
        m_model->setPlace({});
        if (!createStudio()) {
            fail("graphics");
            return;
        }
        m_camera.advance(-1.0f);
        m_port->report("tested", "");
        return;
    }
    const std::optional<bool> isPrepared = prepareTest();
    if (!isPrepared.has_value()) {
        return;
    }
    if (!*isPrepared) {
        m_wantsTest = false;
        m_port->report("testFailed", "");
        return;
    }
    m_items->bring("none", *m_animator, *m_model);
    m_studio.reset();
    m_test = TestGround::create(
        {*m_renderer,
         *m_library,
         *m_graph,
         m_tier,
         *m_space,
         *m_motions,
         *m_animator,
         *m_model,
         *m_items,
         *m_port,
         *m_figure},
        m_roaming,
        m_model->body(),
        Roaming::bearingOf(m_recipe));
    if (m_test == nullptr) {
        m_wantsTest = false;
        m_port->report("testFailed", "");
        if (!createStudio()) {
            fail("graphics");
        }
        return;
    }
    m_renderer->setExposure(1.0f);
    applyQuality();
    m_test->setGuides(m_items->showsGuides());
    m_port->report("testing", "");
}

bool CreatorScene::createMotions() {
    m_space = Creator::BodySpace::create(*m_bodyFile);
    if (m_space == nullptr) {
        return false;
    }
    m_motions = Creator::MotionLibrary::create(*m_motionFile, *m_space);
    if (m_motions == nullptr) {
        return false;
    }
    m_animator = Creator::Animator::create(*m_space, *m_motions);
    const std::optional<std::size_t> left = m_space->findJoint("foot.L");
    const std::optional<std::size_t> right = m_space->findJoint("foot.R");
    if (m_animator == nullptr || !left.has_value() || !right.has_value()) {
        return false;
    }
    m_feet = {*left, *right};
    m_clipCount = m_motions->clipCount();
    return true;
}

bool CreatorScene::createCharacter() {
    m_model = Creator::CharacterModel::create(
        *m_renderer, *m_library, *m_graph, *m_bodyFile, *m_space, Creator::modelQuality(m_tier));
    if (m_model == nullptr) {
        return false;
    }
    m_items = std::make_unique<ItemStage>(
        *m_port, ItemStage::Surroundings{*m_renderer, *m_library, *m_graph, m_tier}, *m_space, *m_motions);
    m_awaited.clear();
    return true;
}

void CreatorScene::keepTier(SceneContext& context) {
    if (wantedTier() == m_tier || m_export != nullptr || m_exportAsked.has_value()) {
        return;
    }
    m_items->bring("none", *m_animator, *m_model);
    const bool showsGuides = m_items->showsGuides();
    clearStudio();
    m_shown.reset();
    m_refines = false;
    if (!createRenderer(context) || !createCharacter()) {
        fail("graphics");
        return;
    }
    m_items->setGuides(showsGuides);
}

void CreatorScene::clearStudio() {
    m_test.reset();
    m_items.reset();
    m_model.reset();
    m_studio.reset();
    m_graph.reset();
    m_postProcess.reset();
    m_renderer.reset();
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
        case CommandVerb::WEAR:
            if (command.m_numbers[0] >= 0.0 && number(0) < static_cast<float>(m_recipe.m_garments.size())) {
                m_recipe.m_garments[static_cast<std::size_t>(command.m_numbers[0])].m_name =
                    command.m_name == "none" ? std::string{} : command.m_name;
            }
            break;
        case CommandVerb::LOOP:
            playClip(command.m_name, true);
            break;
        case CommandVerb::PLAY:
            playClip(command.m_name, false);
            break;
        case CommandVerb::BRING:
            if (!m_items->bring(command.m_name, *m_animator, *m_model)) {
                JUNK_LOG_WARN(TAG, "bringRejected: set=", command.m_name);
            }
            break;
        case CommandVerb::PERFORM:
            if (!m_items->perform(command.m_name, *m_animator)) {
                JUNK_LOG_WARN(TAG, "performRejected: move=", command.m_name);
            }
            break;
        case CommandVerb::GUIDES:
            m_items->setGuides(command.m_numbers[0] != 0.0);
            if (m_test != nullptr) {
                m_test->setGuides(m_items->showsGuides());
            }
            break;
        case CommandVerb::VIEW:
            if (const std::optional<PortraitView> view = portraitView(command.m_name); view.has_value()) {
                m_camera.frame(*view);
            }
            break;
        case CommandVerb::ORBIT:
            orbit(number(0), number(1));
            break;
        case CommandVerb::TURN:
            m_camera.turnTo(number(0));
            break;
        case CommandVerb::ZOOM:
            zoom(number(0));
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
        case CommandVerb::QUALITY:
            if (const std::optional<QualityWish> wish = parseQualityWish(command.m_name); wish.has_value()) {
                m_quality.choose(*wish);
                if (*wish == QualityWish::HIGH) {
                    m_tierChoice.m_most.reset();
                }
                applyQuality();
            }
            break;
        case CommandVerb::HOLD:
            m_quality.hold(levelOf(number(0)));
            applyQuality();
            break;
        case CommandVerb::CAP:
            m_quality.cap(levelOf(number(0)));
            applyQuality();
            break;
        case CommandVerb::PAUSE:
            m_animator->setPaused(number(0) != 0.0f);
            break;
        case CommandVerb::EXPORT:
            if (!m_exportAsked.has_value() && m_export == nullptr) {
                m_exportAsked = exportWish(command, m_clipCount);
            }
            break;
        case CommandVerb::TEST:
            m_wantsTest = command.m_numbers[0] != 0.0;
            break;
        case CommandVerb::STEER:
            if (m_test != nullptr) {
                m_test->steer(number(0), number(1));
            }
            break;
        case CommandVerb::PRESS:
            if (m_test != nullptr) {
                m_test->press(command.m_name, command.m_numbers[0] != 0.0);
            }
            break;
        case CommandVerb::RESTART:
            restartTest(std::nullopt);
            break;
        case CommandVerb::VEHICLE:
            restartTest(vehicleStyle(number(0)));
            break;
        case CommandVerb::QUIT:
            context.requestQuit();
            break;
    }
}

void CreatorScene::restartTest(std::optional<Vehicles::BodyStyle> style) {
    if (m_test == nullptr) {
        return;
    }
    const std::optional<Vehicles::VehicleRecipe> vehicle =
        style.has_value() ? std::optional(randomVehicleOf(*style, m_random)) : std::nullopt;
    if (!m_test->restart(vehicle)) {
        m_wantsTest = false;
    }
}

void CreatorScene::orbit(float yaw, float pitch) {
    if (m_test != nullptr) {
        m_test->orbit(yaw, pitch);
    } else {
        m_camera.orbit(yaw, pitch);
    }
}

void CreatorScene::zoom(float factor) {
    if (m_test != nullptr) {
        m_test->zoom(factor);
    } else {
        m_camera.zoom(factor);
    }
}

void CreatorScene::drag(const Junk::Runtime::FrameUpdate& update) {
    for (const Junk::Platform::Event& event : update.m_events) {
        if (const auto* button = std::get_if<Junk::Platform::MouseButtonEvent>(&event)) {
            m_dragFrom = button->m_pressed ? std::optional(Vec2{button->m_x, button->m_y}) : std::nullopt;
            m_dragPans = button->m_button != Junk::Platform::MouseButton::LEFT && m_test == nullptr;
        } else if (const auto* move = std::get_if<Junk::Platform::MouseMoveEvent>(&event)) {
            if (m_dragFrom.has_value()) {
                const Vec2 moved{move->m_x - m_dragFrom->x, move->m_y - m_dragFrom->y};
                if (m_dragPans) {
                    m_camera.pan(moved.x / static_cast<float>(HEIGHT), -moved.y / static_cast<float>(HEIGHT));
                } else {
                    orbit(-moved.x * TURN_PER_PIXEL, moved.y * RISE_PER_PIXEL);
                }
                m_dragFrom = Vec2{move->m_x, move->m_y};
            }
        } else if (const auto* wheel = std::get_if<Junk::Platform::MouseWheelEvent>(&event)) {
            zoom(std::exp(-wheel->m_deltaY * ZOOM_PER_NOTCH));
        }
    }
}

void CreatorScene::applyQuality() {
    const std::uint32_t most = Render::qualitySettings(m_tier, 0, 0).m_shadows.m_cascadeResolution;
    const std::uint32_t texels = m_quality.index() < SHARP_SHADOWS_FROM ? FEW_SHADOW_TEXELS : most;
    if (m_studio != nullptr) {
        m_studio->setShadowTexels(texels);
    }
    if (m_test != nullptr) {
        m_test->setShadowTexels(texels);
    }
    m_port->report("quality", std::to_string(m_quality.index()) + ' ' + std::to_string(QualityKeeper::LEVELS));
}

void CreatorScene::keepPace(float seconds) {
    const bool busy = !isSettled() || m_export != nullptr;
    if (m_quality.advance(seconds, busy)) {
        applyQuality();
    }
    m_sinceCool += seconds;
    if (m_sinceCool > COOL_CHECK_SECONDS) {
        m_sinceCool = 0.0f;
        m_coolScale = Junk::Runtime::powerLimits(Junk::Platform::readPowerStatus()).m_maxScale;
    }
}

float CreatorScene::renderScale(const QualityLevel& level, const Junk::Platform::SurfaceSize& size) const {
    const float most = Render::qualitySettings(m_tier, size.m_width, size.m_height).m_renderScale;
    const float cool = std::max(m_coolScale, QualityKeeper::levelAt(0).m_scale);
    return std::clamp(most * std::min(level.m_scale, cool), Render::MIN_RENDER_SCALE, 1.0f);
}

Creator::ModelDetail
CreatorScene::detailAt(const QualityLevel& level, const Junk::Platform::SurfaceSize& size, float distance) const {
    const float slope = std::tan(lens().verticalFovRadians * 0.5f);
    return {
        .m_hair = level.m_hair * (m_tier == Render::QualityTier::LOW ? LEAN_HAIR : 1.0f),
        .m_pixelsPerMetre = static_cast<float>(size.m_height) * renderScale(level, size) / (2.0f * slope),
        .m_distance = distance};
}

void CreatorScene::expectWork(const Junk::Platform::SurfaceSize& size) {
    const float distance = m_test != nullptr ? viewDistance() : std::min(m_camera.distance(), m_camera.goalDistance());
    QualityKeeper::Works works{};
    for (std::size_t index = 0; index < works.size(); ++index) {
        const QualityLevel& level = QualityKeeper::levelAt(index);
        const float scale = renderScale(level, size);
        const float picture = static_cast<float>(size.m_width) * static_cast<float>(size.m_height) * scale * scale;
        works[index] = m_model->work(detailAt(level, size, distance), picture);
    }
    if (m_quality.expect(works)) {
        applyQuality();
    }
}

bool CreatorScene::takeOffGarment(std::string_view file) {
    bool wasWorn = false;
    for (Creator::OwnGarment& garment : m_recipe.m_garments) {
        if (!garment.m_name.empty() && file == Creator::garmentFile(garment.m_name)) {
            m_port->report("refused", garment.m_name);
            garment = {};
            wasWorn = true;
        }
    }
    return wasWorn;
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
        if ((file.m_state == FileState::MISSING || !m_model->addFile(name, std::move(file.m_bytes))) &&
            !takeOffGarment(name)) {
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
    m_items->setBody(*m_animator, *m_model);
    if (m_test != nullptr && !m_test->setBody(m_model->body(), Roaming::bearingOf(m_recipe))) {
        m_wantsTest = false;
    }
    m_stillSeconds = newHair ? REFINE_AFTER_SECONDS : 0.0f;
    m_refines = true;
    if (first) {
        m_camera.advance(-1.0f);
        m_port->report("ready", "");
    }
}

bool CreatorScene::isSettled() const noexcept {
    return m_awaited.empty() && !m_refines && m_shown == m_recipe;
}

FileState CreatorScene::gatherForExport(std::span<const std::string> names) {
    FileState state = FileState::READY;
    for (const std::string& name : names) {
        if (m_exportNeeds.contains(name)) {
            continue;
        }
        m_port->request(name);
        RequestedFile file = m_port->take(name);
        if (file.m_state == FileState::MISSING) {
            return FileState::MISSING;
        }
        if (file.m_state == FileState::PENDING) {
            state = FileState::PENDING;
            continue;
        }
        m_exportNeeds.emplace(name, std::move(file.m_bytes));
    }
    return state;
}

void CreatorScene::exportCharacter(SceneContext& context, float seconds) {
    if (m_export == nullptr) {
        if (!m_exportAsked.has_value() || !isSettled()) {
            return;
        }
        const bool needsBlank = m_exportAsked->m_format == Creator::ExportFormat::BLEND;
        std::vector<std::string> needed = m_model->reducedFiles();
        needed.emplace_back(LICENCES_FILE);
        if (needsBlank) {
            needed.emplace_back(BLANK_FILE);
        }
        const FileState state = gatherForExport(needed);
        if (state == FileState::PENDING) {
            return;
        }
        ExportWish wish = *std::exchange(m_exportAsked, std::nullopt);
        m_exportFile = wish.m_file;
        m_exportPercent = -1;
        Creator::PictureFiles files = std::exchange(m_exportNeeds, {});
        if (state == FileState::MISSING) {
            m_port->report("exportFailed", m_exportFile);
            return;
        }
        const std::vector<std::byte> licences = std::move(files[std::string(LICENCES_FILE)]);
        std::vector<std::byte> blank =
            needsBlank ? std::move(files[std::string(BLANK_FILE)]) : std::vector<std::byte>{};
        m_export = std::make_unique<Creator::CharacterExport>(
            context.renderContext()->device(),
            m_model->parts(std::move(files)),
            *m_space,
            *m_motions,
            Creator::ExportOrder{
                .m_format = wish.m_format,
                .m_expression = m_expression,
                .m_details = std::move(wish.m_details),
                .m_clips = std::move(wish.m_clips),
                .m_texels = wish.m_texels,
                .m_mostJoints = wish.m_joints,
                .m_licences = std::string(reinterpret_cast<const char*>(licences.data()), licences.size()),
                .m_blank = std::move(blank)});
        return;
    }
    const std::chrono::duration<float> allowed(std::max(LEAST_EXPORTING, seconds * EXPORTING_SHARE));
    const auto start = std::chrono::steady_clock::now();
    bool isGoing = true;
    while (isGoing && std::chrono::steady_clock::now() - start < allowed) {
        isGoing = m_export->step();
    }
    const int percent = static_cast<int>(m_export->progress() * 100.0f);
    if (isGoing) {
        if (std::exchange(m_exportPercent, percent) != percent) {
            m_port->report("exporting", std::to_string(percent));
        }
        return;
    }
    const std::vector<std::byte> file = m_export->file();
    m_export.reset();
    if (file.empty()) {
        m_port->report("exportFailed", m_exportFile);
        return;
    }
    m_port->deliver(m_exportFile, file);
    m_port->report("exported", m_exportFile);
}

void CreatorScene::showRecipe(float seconds) {
    if (m_export != nullptr) {
        return;
    }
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
    placeCamera(m_camera.transform());
    m_animator->setViewer(m_camera.transform().translation);
}

void CreatorScene::placeCamera(const Junk::Core::Transform& stand) {
    m_graph->setLocalTransform(m_cameraEntity, stand);
    static_cast<void>(m_graph->setComponent(m_cameraEntity, lens()));
}

Render::Camera CreatorScene::lens() const {
    return m_test != nullptr ? m_test->lens() : m_camera.lens();
}

float CreatorScene::viewDistance() const {
    return m_test != nullptr ? m_test->distance() : m_camera.distance();
}

void CreatorScene::lightFeet() {
    std::array<Vec3, 2> feet{};
    for (std::size_t side = 0; side < feet.size(); ++side) {
        feet[side] = m_animator->globals()[m_feet[side]].translation;
        feet[side].y -= m_model->body().m_joints[m_feet[side]].y;
        feet[side].z += 0.05f;
    }
    m_studio->setFeet(feet);
    m_studio->turn(m_camera.yaw(), m_camera.distance());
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
    keepTier(context);
    if (!m_failed) {
        keepPlace();
    }
    if (m_failed) {
        return;
    }
    drag(update);
    keepPace(update.deltaSeconds());
    const float seconds = std::clamp(update.deltaSeconds(), 0.0f, LONGEST_STEP);
    showRecipe(seconds);
    exportCharacter(context, std::min(update.deltaSeconds(), LONGEST_FRAME));
    if (m_failed || !m_shown.has_value()) {
        return;
    }
    if (m_test == nullptr) {
        frameCharacter(seconds);
    } else {
        m_test->advance(update.m_events, seconds);
        placeCamera(m_test->view());
        m_animator->setViewer(m_test->pointOfInterest());
    }
    m_model->setPlace(m_animator->place());
    m_items->prepare(*m_animator, *m_model);
    m_items->advance(*m_animator, *m_model, seconds);
    m_model->pose(*m_animator, seconds);
    if (m_test != nullptr) {
        m_test->strike();
    }
    if (m_studio != nullptr) {
        lightFeet();
    }
}

void CreatorScene::onRender(SceneContext&, const Junk::Runtime::RenderFrame& frame) {
    if (m_failed || !m_shown.has_value() || frame.m_target.isNull()) {
        return;
    }
    const Junk::Platform::SurfaceSize size = frame.logicalSize();
    m_camera.setPicture(static_cast<float>(size.m_width) / static_cast<float>(size.m_height), m_area);
    expectWork(size);
    static_cast<void>(m_postProcess->setRenderScale(renderScale(m_quality.level(), size)));
    if (m_test != nullptr) {
        const float scale = renderScale(m_quality.level(), size);
        m_test->setPicture(
            {.m_height = static_cast<float>(size.m_height) * scale,
             .m_aspect = static_cast<float>(size.m_width) / static_cast<float>(size.m_height)});
    }
    m_model->setDetail(detailAt(m_quality.level(), size, viewDistance()));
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
    m_export.reset();
    clearStudio();
    m_animator.reset();
}

}  // namespace MakersDozen::CharacterCreator
