#include "CreatorScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "CreatorCharacter.h"
#include "CreatorChoices.h"
#include "CreatorOptions.h"
#include "Junk/Assets/AssetSourceInterface.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Assets/PackFailure.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec4.h"
#include "Junk/Pbr/Pbr.h"
#include "Junk/Platform/Event.h"
#include "Junk/Platform/Key.h"
#include "Junk/Render/Camera.h"
#include "Junk/Render/Environment.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/PackScene.h"
#include "Junk/Render/Shadows.h"
#include "Junk/Render/ToneMapping.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Rhi/RenderPass.h"
#include "Junk/Rhi/SwapchainInterface.h"
#include "Junk/Runtime/Application.h"
#include "Junk/Runtime/Frame.h"
#include "Junk/Runtime/LoadProgress.h"
#include "Junk/Runtime/SceneContext.h"
#include "Junk/Skin/Skin.h"
#include "Junk/Strand/Strand.h"
#include "Junk/Ui2d/Font.h"
#include "Junk/Ui2d/Layer.h"
#include "Junk/Ui2d/Layout.h"
#include "Junk/Ui2d/WidgetTree.h"
#include "PackSource.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::string_view TAG = "CharacterCreator";
constexpr char WINDOW_TITLE[] = "MakersDozen Character Creator";
constexpr char USAGE[] =
    "usage: charactercreator [--pack <file.junk>] [--font <file.junk>] [--frames <positive count>] "
    "[--skin-tint <index>] [--outfit <index>] [--hair-style <index>] [--clip <name>] "
    "[--shape <parameter>=<value in 0..1>]... "
    "[--turn <radians>]\n";
constexpr std::string_view FIRST_PACK = MD_CREATOR_FIRST_PACK;
constexpr std::string_view DEFAULT_CLIP = "idle";
constexpr std::string_view TITLE = "Character creator";
constexpr std::string_view HINT = "Drag to turn \xC2\xB7 pinch or scroll to zoom";
constexpr std::string_view DESCRIBE_A_MOVE = "Describe a move: coming with text-to-motion";
constexpr std::string_view CREDIT = "Skin detail from HSRD-100 by Digital Reality Lab, CC BY 4.0";
constexpr std::string_view LOADING = "Loading ";
constexpr float CLIP_FADE_SECONDS = 0.3f;
constexpr float WHEEL_ZOOM_FACTOR = 0.9f;
constexpr float DOUBLE_TAP_SECONDS = 0.35f;
constexpr float TAP_SLOP_PIXELS = 12.0f;

constexpr Junk::Core::Vec2 LANDSCAPE_REFERENCE{1280.0f, 720.0f};
constexpr Junk::Core::Vec2 PORTRAIT_REFERENCE{720.0f, 1280.0f};
constexpr float LANDSCAPE_PANEL_WIDTH = 440.0f;
constexpr float PORTRAIT_PANEL_HEIGHT = 440.0f;
constexpr float MARGIN = 18.0f;
constexpr float GAP = 8.0f;
constexpr float TITLE_HEIGHT = 46.0f;
constexpr float HEADER_HEIGHT = 24.0f;
constexpr float ROW_HEIGHT = 44.0f;
constexpr float ROW_SPACING = 6.0f;
constexpr float SECTION_SPACING = 6.0f;
constexpr float CAPTION_WIDTH = 126.0f;
constexpr float STEP_BUTTON_WIDTH = 44.0f;
constexpr float BAR_HEIGHT = 28.0f;
constexpr std::size_t CHOICES_PER_ROW = 4;
constexpr float TITLE_TEXT = 28.0f;
constexpr float HEADER_TEXT = 19.0f;
constexpr float BODY_TEXT = 18.0f;
constexpr float STATUS_TEXT = 20.0f;
constexpr float CREDIT_TEXT = 15.0f;

constexpr Junk::Core::Vec4 WHITE{1.0f, 1.0f, 1.0f, 1.0f};
constexpr Junk::Core::Vec4 MUTED{0.72f, 0.75f, 0.82f, 1.0f};
constexpr Junk::Core::Vec4 FAINT{0.5f, 0.52f, 0.58f, 1.0f};
constexpr Junk::Core::Vec4 PANEL{0.06f, 0.07f, 0.1f, 0.86f};
constexpr Junk::Core::Vec4 BUTTON{0.18f, 0.2f, 0.26f, 1.0f};
constexpr Junk::Core::Vec4 BUTTON_FOCUSED{0.26f, 0.32f, 0.46f, 1.0f};
constexpr Junk::Core::Vec4 BUTTON_PRESSED{0.14f, 0.2f, 0.36f, 1.0f};
constexpr Junk::Core::Vec4 SELECTED{0.93f, 0.55f, 0.16f, 1.0f};
constexpr Junk::Core::Vec4 PLACEHOLDER{0.16f, 0.17f, 0.2f, 0.9f};
constexpr Junk::Core::Vec4 TRACK{0.12f, 0.13f, 0.17f, 1.0f};
constexpr Junk::Rhi::Color CLEAR_COLOR{.m_red = 0.16f, .m_green = 0.18f, .m_blue = 0.22f, .m_alpha = 1.0f};
constexpr Junk::Core::Vec3 AMBIENT_LIGHT{0.14f, 0.15f, 0.17f};
constexpr float EXPOSURE = 1.0f;
constexpr std::string_view STUDIO_PACK = "studio.junk";
constexpr float STUDIO_INTENSITY = 1.0f;
constexpr Junk::Render::ToneMapping TONE_MAPPING = Junk::Render::ToneMapping::ACES_FITTED;
constexpr std::uint32_t MULTISAMPLED = 4;
constexpr std::uint32_t SINGLE_SAMPLED = 1;
constexpr Junk::Render::ShadowSettings SHADOWS{
    .m_cascadeCount = 1,
    .m_cascadeResolution = 2048,
    .m_distance = 12.0f,
    .m_casterDistance = 10.0f,
    .m_depthBias = 0.01f,
    .m_normalBias = 1.5f};

namespace Ui2d = Junk::Ui2d;
using Junk::Core::Vec2;
using Junk::Platform::Event;
using Junk::Runtime::SceneContext;

bool contains(const Ui2d::PixelRect& rect, float x, float y) {
    return x >= rect.m_x && x < rect.m_x + rect.m_width && y >= rect.m_y && y < rect.m_y + rect.m_height;
}

bool isPress(const Event& event, Junk::Platform::Key key) {
    const auto* keyEvent = std::get_if<Junk::Platform::KeyEvent>(&event);
    return keyEvent != nullptr && keyEvent->m_key == key && keyEvent->m_pressed;
}

Ui2d::ButtonStyle choiceStyle(Ui2d::FontId font) {
    return Ui2d::ButtonStyle{
        .m_normal = BUTTON,
        .m_focused = BUTTON_FOCUSED,
        .m_pressed = BUTTON_PRESSED,
        .m_disabled = SELECTED,
        .m_caption = {.m_font = font, .m_size = BODY_TEXT, .m_color = WHITE, .m_align = Ui2d::TextAlign::CENTER}};
}

Ui2d::ButtonStyle placeholderStyle(Ui2d::FontId font) {
    return Ui2d::ButtonStyle{
        .m_disabled = PLACEHOLDER,
        .m_caption = {.m_font = font, .m_size = BODY_TEXT, .m_color = FAINT, .m_align = Ui2d::TextAlign::CENTER}};
}

}  // namespace

std::unique_ptr<CreatorScene> CreatorScene::create(Junk::Runtime::MainSceneSetup& setup) {
    std::optional<CreatorOptions> options = parseCreatorOptions(setup.m_arguments, FIRST_PACK);
    if (!options.has_value()) {
        std::cerr << USAGE;
        return nullptr;
    }
    setup.m_config.m_platform.m_title = WINDOW_TITLE;
    setup.m_config.m_cpuPrograms = Junk::Pbr::cpuPrograms();
    for (auto programs : {Junk::Skin::cpuPrograms(), Junk::Strand::cpuPrograms(), Ui2d::cpuPrograms()}) {
        for (auto& program : programs) {
            setup.m_config.m_cpuPrograms.push_back(std::move(program));
        }
    }
    return std::unique_ptr<CreatorScene>(new CreatorScene(std::move(*options)));
}

CreatorScene::CreatorScene(CreatorOptions options) : m_options(std::move(options)) {
}

void CreatorScene::onLoad(SceneContext& context) {
    m_context = &context;
    Junk::Rhi::RenderContext* renderContext = context.renderContext();
    if (renderContext == nullptr || renderContext->swapchain() == nullptr) {
        JUNK_LOG_ERROR(TAG, "loadFailed: reason=noRenderer");
        context.requestQuit();
        return;
    }
    const Junk::Rhi::TextureFormat format = renderContext->swapchain()->format();
    std::vector<Junk::Render::MaterialShaderSource> sources;
    for (const std::span<const Junk::Render::MaterialShaderSource> family :
         {Junk::Pbr::shaderSources(), Junk::Skin::shaderSources(), Junk::Strand::shaderSources()}) {
        sources.insert(sources.end(), family.begin(), family.end());
    }
    m_library = Junk::Render::MaterialShaderLibrary::create(sources);
    Junk::Render::ForwardRendererConfig config{
        .m_colorFormat = format,
        .m_clearColor = CLEAR_COLOR,
        .m_ambientLight = AMBIENT_LIGHT,
        .m_exposure = EXPOSURE,
        .m_toneMapping = TONE_MAPPING,
        .m_sampleCount = MULTISAMPLED};
    m_renderer = Junk::Render::ForwardRenderer::create(renderContext->device(), config);
    if (m_renderer == nullptr) {
        JUNK_LOG_WARN(TAG, "multisamplingUnavailable: sampleCount=", MULTISAMPLED);
        config.m_sampleCount = SINGLE_SAMPLED;
        m_renderer = Junk::Render::ForwardRenderer::create(renderContext->device(), config);
    }
    m_layer = Ui2d::Layer::create(renderContext->device(), {.m_colorFormat = format});
    m_source = createPackSource();
    if (m_library == nullptr || m_renderer == nullptr || m_layer == nullptr || m_source == nullptr ||
        !m_renderer->setShadowSettings(SHADOWS)) {
        JUNK_LOG_ERROR(TAG, "loadFailed: reason=resources");
        context.requestQuit();
        return;
    }
    m_fontPending = true;
    m_fontRead = std::make_shared<std::optional<Junk::Assets::AssetReadResult>>();
    m_source->read(
        m_options.m_fontPath, [slot = m_fontRead](Junk::Assets::AssetReadResult result) { *slot = std::move(result); });
    m_studioRead = std::make_shared<std::optional<Junk::Assets::AssetReadResult>>();
    m_source->read(std::string(STUDIO_PACK), [slot = m_studioRead](Junk::Assets::AssetReadResult result) {
        *slot = std::move(result);
    });
    readPack(m_options.m_packPath);
}

Junk::Runtime::LoadProgress CreatorScene::onLoadUpdate(SceneContext& context) {
    if (m_fontPending && m_fontRead != nullptr && m_fontRead->has_value()) {
        onFontRead(std::move(**m_fontRead));
        m_fontRead.reset();
        m_fontPending = false;
    }
    if (m_characterRead != nullptr && m_characterRead->has_value()) {
        onCharacterRead(std::move(**m_characterRead));
    }
    if (m_studioRead != nullptr && m_studioRead->has_value()) {
        onStudioRead(std::move(**m_studioRead));
    }
    if (m_failed) {
        context.requestQuit();
        return {};
    }
    const std::uint32_t loaded =
        (m_fontPending ? 0u : 1u) + (m_character != nullptr ? 1u : 0u) + (m_studioRead == nullptr ? 1u : 0u);
    return loaded == 3 ? Junk::Runtime::LoadProgress{} : Junk::Runtime::LoadProgress{.m_loaded = loaded, .m_total = 3};
}

void CreatorScene::readPack(const std::string& path) {
    JUNK_LOG_INFO(TAG, "readingPack: path=", std::string_view(path));
    m_readingPath = path;
    m_characterRead = std::make_shared<std::optional<Junk::Assets::AssetReadResult>>();
    m_source->read(path, [slot = m_characterRead](Junk::Assets::AssetReadResult result) { *slot = std::move(result); });
    refreshWidgets();
}

void CreatorScene::onFontRead(Junk::Assets::AssetReadResult result) {
    if (!result) {
        JUNK_LOG_WARN(TAG, "fontUnavailable: path=", std::string_view(m_options.m_fontPath), ", text=none");
        return;
    }
    const Junk::Assets::PackReadResult pack = Junk::Assets::Pack::read(std::move(result).value());
    if (!pack) {
        JUNK_LOG_WARN(TAG, "fontUnavailable: ", Junk::Assets::describe(pack.error()), ", text=none");
        return;
    }
    const Ui2d::FontReadResult font = Ui2d::readFont(pack.value());
    const std::optional<Ui2d::FontId> added =
        font.hasValue() ? m_layer->addFont(font.value().m_font, font.value().m_atlas) : std::nullopt;
    if (!added.has_value()) {
        JUNK_LOG_WARN(TAG, "fontUnavailable: reason=notAFontPack, text=none");
        return;
    }
    m_font = *added;
}

void CreatorScene::onStudioRead(Junk::Assets::AssetReadResult result) {
    m_studioRead.reset();
    if (!result) {
        JUNK_LOG_WARN(TAG, "studioUnavailable: path=", STUDIO_PACK, ", light=ambient");
        return;
    }
    const Junk::Assets::PackReadResult pack = Junk::Assets::Pack::read(std::move(result).value());
    if (!pack) {
        JUNK_LOG_WARN(TAG, "studioUnavailable: ", Junk::Assets::describe(pack.error()), ", light=ambient");
        return;
    }
    m_studio = Junk::Render::PackScene::create(*m_renderer, *m_library, pack.value());
    if (m_studio == nullptr || m_studio->environments().empty()) {
        JUNK_LOG_WARN(TAG, "studioUnavailable: reason=noEnvironment, light=ambient");
        m_studio.reset();
        return;
    }
    turnStudio();
}

void CreatorScene::turnStudio() {
    if (m_studio == nullptr) {
        return;
    }
    m_studioYaw = m_camera.yaw();
    if (!m_renderer->setEnvironment(
            m_studio->environments().front(),
            Junk::Render::EnvironmentSettings{.m_intensity = STUDIO_INTENSITY, .m_rotation = m_studioYaw})) {
        JUNK_LOG_WARN(TAG, "studioUnavailable: reason=rejected, light=ambient");
        m_studio.reset();
    }
}

void CreatorScene::onCharacterRead(Junk::Assets::AssetReadResult result) {
    m_characterRead.reset();
    const std::string path = std::exchange(m_readingPath, {});
    std::unique_ptr<CreatorCharacter> character;
    if (!result) {
        JUNK_LOG_ERROR(
            TAG, "packUnavailable: path=", std::string_view(path), ", error=", static_cast<int>(result.error()));
    } else if (Junk::Assets::PackReadResult pack = Junk::Assets::Pack::read(std::move(result).value()); !pack) {
        JUNK_LOG_ERROR(
            TAG, "packUnreadable: path=", std::string_view(path), ", ", Junk::Assets::describe(pack.error()));
    } else {
        character = CreatorCharacter::create(*m_renderer, *m_library, pack.value());
    }
    if (character == nullptr) {
        if (m_character == nullptr) {
            m_failed = true;
            return;
        }
        m_choices.m_pick = m_shown.m_pick;
        refreshWidgets();
        return;
    }
    placeCharacter(std::move(character));
}

void CreatorScene::placeCharacter(std::unique_ptr<CreatorCharacter> character) {
    const bool first = m_character == nullptr;
    const Character::CreatorPick worn = Character::creatorPickOf(character->kit());
    if (first) {
        m_choices.m_pick = worn;
        const std::span<const std::string> clips = character->clips();
        const bool hasDefault = std::ranges::find(clips, DEFAULT_CLIP) != clips.end();
        m_choices.m_clip = hasDefault ? std::string(DEFAULT_CLIP) : (clips.empty() ? std::string() : clips.front());
    }
    Character::CharacterShape& shape = character->shape();
    for (const auto& [parameter, value] : m_choices.m_shape) {
        if (const std::optional<std::size_t> index = shape.findParameter(parameter); index.has_value()) {
            static_cast<void>(shape.setValue(*index, value));
        }
    }
    if (!m_choices.m_clip.empty() && !character->play(m_choices.m_clip, 0.0f)) {
        JUNK_LOG_WARN(TAG, "clipUnavailable: clip=", std::string_view(m_choices.m_clip));
    }
    character->update(0.0f);
    if (first) {
        m_camera.frame(character->posedBounds());
        m_camera.turn(m_options.m_turnRadians);
    }
    m_character = std::move(character);
    m_shown = m_choices;
    m_shown.m_pick = worn;
    if (first) {
        applyStartOptions();
    }
    if (m_choices.m_pick != m_shown.m_pick) {
        pickVariant(m_choices.m_pick);
    }
    refreshWidgets();
}

void CreatorScene::applyStartOptions() {
    Character::CharacterShape& shape = m_character->shape();
    for (const auto& [parameter, value] : m_options.m_shape) {
        if (const std::optional<std::size_t> index = shape.findParameter(parameter); index.has_value()) {
            static_cast<void>(shape.setValue(*index, value));
            m_choices.m_shape.insert_or_assign(parameter, shape.value(*index));
        } else {
            JUNK_LOG_WARN(TAG, "unknownParameter: parameter=", std::string_view(parameter));
        }
    }
    if (m_options.m_clip.has_value()) {
        pickClip(*m_options.m_clip);
    }
    m_choices.m_pick.m_skinTint = m_options.m_skinTint.value_or(m_choices.m_pick.m_skinTint);
    m_choices.m_pick.m_outfit = m_options.m_outfit.value_or(m_choices.m_pick.m_outfit);
    m_choices.m_pick.m_hairStyle = m_options.m_hairStyle.value_or(m_choices.m_pick.m_hairStyle);
}

void CreatorScene::pickVariant(const Character::CreatorPick& pick) {
    m_choices.m_pick = pick;
    if (m_characterRead != nullptr || m_character == nullptr) {
        refreshWidgets();
        return;
    }
    if (pick == m_shown.m_pick) {
        refreshWidgets();
        return;
    }
    if (pick.m_outfit == m_shown.m_pick.m_outfit) {
        if (m_character->wear(pick)) {
            m_shown.m_pick = pick;
        } else {
            JUNK_LOG_WARN(TAG, "noSuchLook: skinTint=", pick.m_skinTint, ", hairStyle=", pick.m_hairStyle);
            m_choices.m_pick = m_shown.m_pick;
        }
        refreshWidgets();
        return;
    }
    const std::optional<std::string> path = variantPackPath(m_character->kit(), pick);
    if (!path.has_value()) {
        JUNK_LOG_WARN(
            TAG,
            "noSuchVariant: skinTint=",
            pick.m_skinTint,
            ", outfit=",
            pick.m_outfit,
            ", hairStyle=",
            pick.m_hairStyle);
        m_choices.m_pick = m_shown.m_pick;
        refreshWidgets();
        return;
    }
    readPack(*path);
}

void CreatorScene::pickClip(const std::string& clip) {
    if (m_character == nullptr || !m_character->play(clip, CLIP_FADE_SECONDS)) {
        JUNK_LOG_WARN(TAG, "clipUnavailable: clip=", std::string_view(clip));
        return;
    }
    m_choices.m_clip = clip;
    m_shown.m_clip = clip;
    refreshWidgets();
}

void CreatorScene::setShapeValue(std::size_t slider, float value) {
    if (m_character == nullptr || slider >= m_sliders.size()) {
        return;
    }
    Character::CharacterShape& shape = m_character->shape();
    const std::optional<std::size_t> index = shape.findParameter(m_sliders[slider].m_parameter);
    if (!index.has_value() || !shape.setValue(*index, value)) {
        return;
    }
    m_choices.m_shape.insert_or_assign(m_sliders[slider].m_parameter, shape.value(*index));
    m_shown.m_shape = m_choices.m_shape;
    refreshWidgets();
}

void CreatorScene::buildWidgets(bool portrait) {
    m_sliders.clear();
    m_skinTintButtons.clear();
    m_outfitButtons.clear();
    m_hairStyleButtons.clear();
    m_clipButtons.clear();
    m_drag.reset();
    std::unique_ptr<Ui2d::WidgetTree> tree = Ui2d::WidgetTree::create();
    const Ui2d::WidgetId root = tree->root();
    const Vec2 reference = portrait ? PORTRAIT_REFERENCE : LANDSCAPE_REFERENCE;
    const Ui2d::Placement panelPlacement =
        portrait ? Ui2d::Placement{.m_anchor = Ui2d::Anchor::BOTTOM, .m_size = {reference.x, PORTRAIT_PANEL_HEIGHT}}
                 : Ui2d::Placement{.m_anchor = Ui2d::Anchor::TOP_RIGHT, .m_size = {LANDSCAPE_PANEL_WIDTH, reference.y}};
    const std::optional<Ui2d::WidgetId> status = tree->addLabel(
        root,
        {.m_offset = {MARGIN, MARGIN + HEADER_HEIGHT}, .m_size = {reference.x - MARGIN * 2.0f, HEADER_HEIGHT}},
        "",
        Ui2d::LabelStyle{.m_font = m_font, .m_size = STATUS_TEXT, .m_color = WHITE});
    const std::optional<Ui2d::WidgetId> hint = tree->addLabel(
        root,
        {.m_offset = {MARGIN, MARGIN}, .m_size = {reference.x - MARGIN * 2.0f, HEADER_HEIGHT}},
        std::string(HINT),
        Ui2d::LabelStyle{.m_font = m_font, .m_size = BODY_TEXT, .m_color = MUTED});
    const float viewWidth = portrait ? reference.x : reference.x - LANDSCAPE_PANEL_WIDTH;
    const std::optional<Ui2d::WidgetId> credit = tree->addLabel(
        root,
        {.m_anchor = Ui2d::Anchor::BOTTOM_LEFT,
         .m_offset = {MARGIN, -MARGIN / 2.0f - (portrait ? PORTRAIT_PANEL_HEIGHT : 0.0f)},
         .m_size = {viewWidth - MARGIN * 2.0f, HEADER_HEIGHT}},
        std::string(CREDIT),
        Ui2d::LabelStyle{.m_font = m_font, .m_size = CREDIT_TEXT, .m_color = FAINT});
    const std::optional<Ui2d::WidgetId> panel =
        tree->addPanel(root, panelPlacement, Ui2d::PanelStyle{.m_color = PANEL});
    if (!status || !hint || !credit || !panel ||
        !tree->addLabel(
            *panel,
            {.m_offset = {MARGIN, MARGIN / 2.0f}, .m_size = {reference.x - MARGIN * 2.0f, TITLE_HEIGHT}},
            std::string(TITLE),
            Ui2d::LabelStyle{.m_font = m_font, .m_size = TITLE_TEXT, .m_color = WHITE})) {
        JUNK_LOG_ERROR(TAG, "buildWidgetsFailed");
        return;
    }
    m_status = *status;
    m_panel = *panel;

    const float top = MARGIN / 2.0f + TITLE_HEIGHT;
    const float panelWidth = portrait ? reference.x : LANDSCAPE_PANEL_WIDTH;
    const float columnWidth = portrait ? (panelWidth - MARGIN * 3.0f) / 2.0f : panelWidth - MARGIN * 2.0f;
    Column body{.m_x = MARGIN, .m_y = top, .m_width = columnWidth};
    Column choices = portrait ? Column{.m_x = MARGIN * 2.0f + columnWidth, .m_y = top, .m_width = columnWidth} : body;
    Column& looks = portrait ? choices : body;

    const Character::CharacterShape& shape = m_character->shape();
    if (!shape.parameters().empty()) {
        addHeader(*tree, body, "Body");
        for (std::size_t parameter = 0; parameter < shape.parameters().size(); ++parameter) {
            addSlider(*tree, body, parameter);
        }
        body.m_y += SECTION_SPACING;
    }
    if (!portrait) {
        looks.m_y = body.m_y;
    }
    const Character::CreatorKitComponent& kit = m_character->kit();
    if (kit.m_skinTintLabels.size() > 1) {
        addHeader(*tree, looks, "Skin");
        m_skinTintButtons = addChoices(*tree, looks, kit.m_skinTintLabels, [this](std::size_t index) {
            Character::CreatorPick pick = m_choices.m_pick;
            pick.m_skinTint = index;
            pickVariant(pick);
        });
        looks.m_y += SECTION_SPACING;
    }
    if (kit.m_outfitLabels.size() > 1) {
        addHeader(*tree, looks, "Outfit");
        m_outfitButtons = addChoices(*tree, looks, kit.m_outfitLabels, [this](std::size_t index) {
            Character::CreatorPick pick = m_choices.m_pick;
            pick.m_outfit = index;
            pickVariant(pick);
        });
        looks.m_y += SECTION_SPACING;
    }
    if (kit.m_hairStyleLabels.size() > 1) {
        addHeader(*tree, looks, "Hair");
        m_hairStyleButtons = addChoices(*tree, looks, kit.m_hairStyleLabels, [this](std::size_t index) {
            Character::CreatorPick pick = m_choices.m_pick;
            pick.m_hairStyle = index;
            pickVariant(pick);
        });
        looks.m_y += SECTION_SPACING;
    }
    const std::span<const std::string> clips = m_character->clips();
    if (!clips.empty()) {
        std::vector<std::string> labels;
        for (const std::string& clip : clips) {
            labels.push_back(displayName(clip));
        }
        addHeader(*tree, looks, "Move");
        m_clipButtons = addChoices(*tree, looks, labels, [this](std::size_t index) {
            if (m_character != nullptr && index < m_character->clips().size()) {
                pickClip(m_character->clips()[index]);
            }
        });
        looks.m_y += SECTION_SPACING;
    }
    const float describeY = portrait ? std::max(body.m_y, choices.m_y) : looks.m_y;
    const std::optional<Ui2d::WidgetId> describe = tree->addButton(
        *panel,
        {.m_offset = {MARGIN, describeY}, .m_size = {panelWidth - MARGIN * 2.0f, ROW_HEIGHT}},
        std::string(DESCRIBE_A_MOVE),
        placeholderStyle(m_font),
        {});
    if (describe.has_value()) {
        static_cast<void>(tree->setEnabled(*describe, false));
    }
    m_widgets = std::move(tree);
    m_portrait = portrait;
    refreshWidgets();
}

void CreatorScene::addHeader(Ui2d::WidgetTree& tree, Column& column, const std::string& text) const {
    static_cast<void>(tree.addLabel(
        m_panel,
        {.m_offset = {column.m_x, column.m_y}, .m_size = {column.m_width, HEADER_HEIGHT}},
        text,
        Ui2d::LabelStyle{.m_font = m_font, .m_size = HEADER_TEXT, .m_color = MUTED}));
    column.m_y += HEADER_HEIGHT;
}

void CreatorScene::addSlider(Ui2d::WidgetTree& tree, Column& column, std::size_t parameter) {
    const std::size_t slider = m_sliders.size();
    const float barX = column.m_x + CAPTION_WIDTH + STEP_BUTTON_WIDTH + GAP * 2.0f;
    const float barWidth = column.m_width - CAPTION_WIDTH - STEP_BUTTON_WIDTH * 2.0f - GAP * 4.0f;
    const Ui2d::ButtonStyle stepStyle = choiceStyle(m_font);
    const std::optional<Ui2d::WidgetId> caption = tree.addLabel(
        m_panel,
        {.m_offset = {column.m_x, column.m_y}, .m_size = {CAPTION_WIDTH, ROW_HEIGHT}},
        "",
        Ui2d::LabelStyle{.m_font = m_font, .m_size = BODY_TEXT, .m_color = WHITE});
    const std::optional<Ui2d::WidgetId> minus = tree.addButton(
        m_panel,
        {.m_offset = {column.m_x + CAPTION_WIDTH + GAP, column.m_y}, .m_size = {STEP_BUTTON_WIDTH, ROW_HEIGHT}},
        "-",
        stepStyle,
        [this, slider]() {
            if (m_character != nullptr) {
                const Character::CharacterShape& shape = m_character->shape();
                const auto index = shape.findParameter(m_sliders[slider].m_parameter);
                setShapeValue(slider, steppedValue(index.has_value() ? shape.value(*index) : 0.0f, -1));
            }
        });
    const std::optional<Ui2d::WidgetId> bar = tree.addProgressBar(
        m_panel,
        {.m_offset = {barX, column.m_y + (ROW_HEIGHT - BAR_HEIGHT) / 2.0f}, .m_size = {barWidth, BAR_HEIGHT}},
        Ui2d::ProgressBarStyle{.m_track = TRACK, .m_fill = SELECTED, .m_padding = 3.0f},
        0.0f);
    const std::optional<Ui2d::WidgetId> plus = tree.addButton(
        m_panel,
        {.m_offset = {column.m_x + column.m_width - STEP_BUTTON_WIDTH, column.m_y},
         .m_size = {STEP_BUTTON_WIDTH, ROW_HEIGHT}},
        "+",
        stepStyle,
        [this, slider]() {
            if (m_character != nullptr) {
                const Character::CharacterShape& shape = m_character->shape();
                const auto index = shape.findParameter(m_sliders[slider].m_parameter);
                setShapeValue(slider, steppedValue(index.has_value() ? shape.value(*index) : 0.0f, 1));
            }
        });
    column.m_y += ROW_HEIGHT + ROW_SPACING;
    if (!caption || !minus || !bar || !plus) {
        JUNK_LOG_ERROR(TAG, "buildWidgetsFailed: slider=", slider);
        return;
    }
    m_sliders.push_back(
        Slider{.m_parameter = m_character->shape().parameters()[parameter], .m_caption = *caption, .m_bar = *bar});
}

std::vector<Ui2d::WidgetId> CreatorScene::addChoices(
    Ui2d::WidgetTree& tree,
    Column& column,
    std::span<const std::string> labels,
    const std::function<void(std::size_t)>& onPick) {
    std::vector<Ui2d::WidgetId> buttons;
    const std::size_t perRow = std::min(labels.size(), CHOICES_PER_ROW);
    const float width = (column.m_width - GAP * static_cast<float>(perRow - 1)) / static_cast<float>(perRow);
    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float x = column.m_x + static_cast<float>(index % perRow) * (width + GAP);
        const float y = column.m_y + static_cast<float>(index / perRow) * (ROW_HEIGHT + ROW_SPACING);
        const std::optional<Ui2d::WidgetId> button = tree.addButton(
            m_panel,
            {.m_offset = {x, y}, .m_size = {width, ROW_HEIGHT}},
            labels[index],
            choiceStyle(m_font),
            [onPick, index]() { onPick(index); });
        if (button.has_value()) {
            buttons.push_back(*button);
        }
    }
    const std::size_t rows = (labels.size() + perRow - 1) / perRow;
    column.m_y += static_cast<float>(rows) * (ROW_HEIGHT + ROW_SPACING);
    return buttons;
}

void CreatorScene::refreshWidgets() {
    if (m_widgets == nullptr || m_character == nullptr) {
        return;
    }
    const Character::CharacterShape& shape = m_character->shape();
    for (const Slider& slider : m_sliders) {
        const std::optional<std::size_t> index = shape.findParameter(slider.m_parameter);
        const float value = index.has_value() ? shape.value(*index) : 0.0f;
        static_cast<void>(m_widgets->setText(slider.m_caption, sliderCaption(slider.m_parameter, value)));
        static_cast<void>(m_widgets->setValue(slider.m_bar, value));
    }
    for (std::size_t index = 0; index < m_skinTintButtons.size(); ++index) {
        static_cast<void>(m_widgets->setEnabled(m_skinTintButtons[index], index != m_choices.m_pick.m_skinTint));
    }
    for (std::size_t index = 0; index < m_outfitButtons.size(); ++index) {
        static_cast<void>(m_widgets->setEnabled(m_outfitButtons[index], index != m_choices.m_pick.m_outfit));
    }
    for (std::size_t index = 0; index < m_hairStyleButtons.size(); ++index) {
        static_cast<void>(m_widgets->setEnabled(m_hairStyleButtons[index], index != m_choices.m_pick.m_hairStyle));
    }
    const std::span<const std::string> clips = m_character->clips();
    for (std::size_t index = 0; index < m_clipButtons.size() && index < clips.size(); ++index) {
        static_cast<void>(m_widgets->setEnabled(m_clipButtons[index], clips[index] != m_shown.m_clip));
    }
    const std::string status =
        m_characterRead != nullptr
            ? std::string(LOADING) + variantDescription(m_character->kit(), m_choices.m_pick) + "..."
            : std::string();
    static_cast<void>(m_widgets->setText(m_status, status));
}

void CreatorScene::onEnter(SceneContext&) {
    JUNK_LOG_INFO(TAG, "entered");
}

void CreatorScene::onUpdate(SceneContext& context, const Junk::Runtime::FrameUpdate& update) {
    if (m_characterRead != nullptr && m_characterRead->has_value()) {
        onCharacterRead(std::move(**m_characterRead));
    }
    std::vector<Event> remaining(update.m_events.begin(), update.m_events.end());
    if (m_widgets != nullptr) {
        handleSliderDrags(update.m_events);
        remaining = m_widgets->handleEvents(update.m_events);
    }
    for (const Event& event : remaining) {
        if (isPress(event, Junk::Platform::Key::ESCAPE) || isPress(event, Junk::Platform::Key::BACK)) {
            context.requestQuit();
        }
    }
    m_seconds += update.deltaSeconds();
    handleTurntable(remaining, m_picture.y, m_seconds);
    if (m_character != nullptr) {
        m_character->update(update.deltaSeconds());
        m_camera.follow(m_character->posedBounds(), update.deltaSeconds());
    }
    ++m_frameCount;
    if (m_options.m_maxFrames.has_value() && m_frameCount >= *m_options.m_maxFrames && m_characterRead == nullptr) {
        JUNK_LOG_INFO(TAG, "quitting: frames=", m_frameCount);
        context.requestQuit();
    }
}

void CreatorScene::handleSliderDrags(std::span<const Event> events) {
    const auto sliderAt = [this](float x, float y) -> std::optional<std::size_t> {
        for (std::size_t slider = 0; slider < m_sliders.size(); ++slider) {
            const std::optional<Ui2d::PixelRect> rect = m_widgets->rect(m_sliders[slider].m_bar);
            if (rect.has_value() && contains(*rect, x, y)) {
                return slider;
            }
        }
        return std::nullopt;
    };
    const auto dragTo = [this](float x) {
        const std::optional<Ui2d::PixelRect> rect = m_widgets->rect(m_sliders[m_drag->m_slider].m_bar);
        if (rect.has_value()) {
            setShapeValue(m_drag->m_slider, sliderValueAt(*rect, x));
        }
    };
    for (const Event& event : events) {
        if (const auto* button = std::get_if<Junk::Platform::MouseButtonEvent>(&event);
            button != nullptr && button->m_button == Junk::Platform::MouseButton::LEFT) {
            const std::optional<std::size_t> slider =
                button->m_pressed ? sliderAt(button->m_x, button->m_y) : std::nullopt;
            m_drag = slider.has_value() ? std::optional<Drag>(Drag{.m_slider = *slider}) : std::nullopt;
            if (m_drag.has_value()) {
                dragTo(button->m_x);
            }
        } else if (const auto* move = std::get_if<Junk::Platform::MouseMoveEvent>(&event);
                   move != nullptr && m_drag.has_value() && !m_drag->m_touch.has_value()) {
            dragTo(move->m_x);
        } else if (const auto* touch = std::get_if<Junk::Platform::TouchEvent>(&event)) {
            const bool ours = m_drag.has_value() && m_drag->m_touch == touch->m_touchId;
            if (touch->m_phase == Junk::Platform::TouchPhase::DOWN && !m_drag.has_value()) {
                if (const std::optional<std::size_t> slider = sliderAt(touch->m_x, touch->m_y); slider.has_value()) {
                    m_drag = Drag{.m_slider = *slider, .m_touch = touch->m_touchId};
                    dragTo(touch->m_x);
                }
            } else if (touch->m_phase == Junk::Platform::TouchPhase::MOVE && ours) {
                dragTo(touch->m_x);
            } else if (ours) {
                m_drag.reset();
            }
        }
    }
}

void CreatorScene::handleTurntable(std::span<const Event> events, float pictureHeight, float seconds) {
    const float height = std::max(pictureHeight, 1.0f);
    const float radiansPerPixel = std::numbers::pi_v<float> / height;
    const auto onPicture = [this](Vec2 at) {
        return Vec2{at.x / std::max(m_picture.x, 1.0f) * 2.0f - 1.0f, 1.0f - at.y / std::max(m_picture.y, 1.0f) * 2.0f};
    };
    const auto tapped = [this, seconds](Vec2 at) {
        const bool twice = m_lastTap.has_value() && seconds - m_lastTap->m_seconds < DOUBLE_TAP_SECONDS &&
                           std::hypot(at.x - m_lastTap->m_at.x, at.y - m_lastTap->m_at.y) < TAP_SLOP_PIXELS;
        if (twice) {
            m_camera.resetFocus();
            m_lastTap.reset();
        } else {
            m_lastTap = Tap{.m_at = at, .m_seconds = seconds};
        }
    };
    for (const Event& event : events) {
        if (const auto* button = std::get_if<Junk::Platform::MouseButtonEvent>(&event)) {
            const Vec2 at{button->m_x, button->m_y};
            m_hover = at;
            if (button->m_button == Junk::Platform::MouseButton::LEFT) {
                if (!button->m_pressed && m_mouse.has_value() && !m_mouse->m_moved) {
                    tapped(at);
                }
                m_mouse = button->m_pressed ? std::optional<MouseDrag>(MouseDrag{.m_at = at}) : std::nullopt;
            } else if (
                button->m_button == Junk::Platform::MouseButton::RIGHT ||
                button->m_button == Junk::Platform::MouseButton::MIDDLE) {
                m_mouse =
                    button->m_pressed ? std::optional<MouseDrag>(MouseDrag{.m_at = at, .m_pans = true}) : std::nullopt;
            }
        } else if (const auto* move = std::get_if<Junk::Platform::MouseMoveEvent>(&event)) {
            const Vec2 at{move->m_x, move->m_y};
            m_hover = at;
            if (m_mouse.has_value()) {
                const Vec2 by{at.x - m_mouse->m_at.x, at.y - m_mouse->m_at.y};
                if (m_mouse->m_pans) {
                    m_camera.pan(Vec2{by.x / height, -by.y / height});
                } else {
                    m_camera.turn(-by.x * radiansPerPixel);
                }
                m_mouse->m_moved = m_mouse->m_moved || std::hypot(by.x, by.y) > 0.0f;
                m_mouse->m_at = at;
            }
        } else if (const auto* wheel = std::get_if<Junk::Platform::MouseWheelEvent>(&event)) {
            m_camera.zoomAt(std::pow(WHEEL_ZOOM_FACTOR, wheel->m_deltaY), onPicture(m_hover));
        } else if (const auto* touch = std::get_if<Junk::Platform::TouchEvent>(&event)) {
            const auto found = std::ranges::find(m_pointers, touch->m_touchId, &Pointer::m_touch);
            const Vec2 at{touch->m_x, touch->m_y};
            if (touch->m_phase == Junk::Platform::TouchPhase::DOWN) {
                if (found == m_pointers.end() && m_pointers.size() < 2) {
                    m_pointers.push_back(Pointer{.m_touch = touch->m_touchId, .m_at = at, .m_from = at});
                    m_pinched = m_pinched || m_pointers.size() > 1;
                }
            } else if (touch->m_phase != Junk::Platform::TouchPhase::MOVE) {
                if (found != m_pointers.end()) {
                    const bool tap = touch->m_phase == Junk::Platform::TouchPhase::UP && m_pointers.size() == 1 &&
                                     !m_pinched &&
                                     std::hypot(at.x - found->m_from.x, at.y - found->m_from.y) < TAP_SLOP_PIXELS;
                    m_pointers.erase(found);
                    if (tap) {
                        tapped(at);
                    }
                    if (m_pointers.empty()) {
                        m_pinched = false;
                    }
                }
            } else if (found != m_pointers.end()) {
                if (m_pointers.size() == 1) {
                    if (!m_pinched) {
                        m_camera.turn(-(at.x - found->m_at.x) * radiansPerPixel);
                    }
                } else {
                    const Pointer& other = m_pointers[found == m_pointers.begin() ? 1 : 0];
                    const float before = std::hypot(found->m_at.x - other.m_at.x, found->m_at.y - other.m_at.y);
                    const float after = std::hypot(at.x - other.m_at.x, at.y - other.m_at.y);
                    const Vec2 middleBefore{
                        (found->m_at.x + other.m_at.x) * 0.5f, (found->m_at.y + other.m_at.y) * 0.5f};
                    const Vec2 middleAfter{(at.x + other.m_at.x) * 0.5f, (at.y + other.m_at.y) * 0.5f};
                    m_camera.pan(
                        Vec2{(middleAfter.x - middleBefore.x) / height, -(middleAfter.y - middleBefore.y) / height});
                    if (before > 0.0f && after > 0.0f) {
                        m_camera.zoomAt(before / after, onPicture(middleAfter));
                    }
                }
                found->m_at = at;
            }
        }
    }
}

void CreatorScene::onRender(SceneContext&, const Junk::Runtime::RenderFrame& frame) {
    if (m_character == nullptr || frame.m_target.isNull()) {
        return;
    }
    const Junk::Platform::SurfaceSize logical = frame.logicalSize();
    m_picture = Vec2{static_cast<float>(logical.m_width), static_cast<float>(logical.m_height)};
    const bool portrait = m_picture.y > m_picture.x;
    if (m_widgets == nullptr || m_portrait != portrait) {
        buildWidgets(portrait);
    }
    const float scale = Ui2d::scaleToFit(m_picture, portrait ? PORTRAIT_REFERENCE : LANDSCAPE_REFERENCE);
    if (m_widgets != nullptr) {
        m_widgets->layout(m_picture, scale);
        const std::optional<Ui2d::PixelRect> panel = m_widgets->rect(m_panel);
        m_camera.setView(
            m_picture.y > 0.0f ? m_picture.x / m_picture.y : 1.0f,
            panel.has_value() ? viewAreaBeside(*panel, m_picture) : ViewArea{});
    }
    if (m_studio != nullptr && m_camera.yaw() != m_studioYaw) {
        turnStudio();
    }
    Junk::Render::SceneGraph& scene = m_character->scene();
    scene.setLocalTransform(m_character->camera(), m_camera.transform());
    static_cast<void>(scene.setComponent(m_character->camera(), m_camera.camera()));
    scene.updateWorldMatrices();
    const Junk::Render::RenderTarget output{
        .m_view = frame.m_target,
        .m_width = frame.m_targetSize.m_width,
        .m_height = frame.m_targetSize.m_height,
        .m_transform = frame.m_targetTransform};
    const Junk::Render::RenderResult rendered = m_renderer->render(scene, m_character->camera(), output);
    if (!rendered) {
        JUNK_LOG_ERROR(TAG, "renderFailed");
        return;
    }
    if (m_widgets == nullptr) {
        return;
    }
    static_cast<void>(m_layer->setScale(scale));
    m_widgets->draw(*m_layer);
    const Ui2d::LayerResult ui = m_layer->render(output);
    if (!ui) {
        JUNK_LOG_ERROR(TAG, "uiFailed: error=", static_cast<int>(ui.error()));
    }
}

void CreatorScene::onExit(SceneContext&) {
    JUNK_LOG_INFO(TAG, "exited");
}

void CreatorScene::onUnload(SceneContext&) {
    m_widgets.reset();
    m_character.reset();
    if (m_renderer != nullptr) {
        m_renderer->clearEnvironment();
    }
    m_studio.reset();
    m_studioRead.reset();
    m_characterRead.reset();
    m_fontRead.reset();
    m_layer.reset();
    m_renderer.reset();
    m_library.reset();
    m_source.reset();
    JUNK_LOG_INFO(TAG, "unloaded");
}

}  // namespace MakersDozen::CharacterCreator
