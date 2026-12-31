#include "CreatorScene.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <locale>
#include <numbers>
#include <span>
#include <sstream>
#include <utility>
#include <variant>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Platform/PowerStatus.h"
#include "Junk/Platform/SystemMemory.h"
#include "Junk/Render/Camera.h"
#include "Junk/Rhi/RenderContext.h"
#include "Junk/Rhi/SwapchainInterface.h"
#include "Junk/Runtime/DynamicResolution.h"
#include "Junk/Runtime/SceneContext.h"
#include "Junk/Upscale/Upscale.h"
#include "MakersDozen/Driving/BoatOnWater.h"
#include "MakersDozen/Driving/DrivingSetup.h"
#include "MakersDozen/Vehicles/PartFile.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"

namespace MakersDozen::VehicleCreator {

namespace Render = Junk::Render;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Runtime::SceneContext;
using Vehicles::Part;

namespace {

constexpr std::string_view TAG = "VehicleCreator";
constexpr std::string_view TITLE = "Vehicle Creator";
constexpr std::string_view QUALITY_OPTION = "--quality";
constexpr std::uint32_t MOST_ENTITIES = 512;
constexpr std::uint32_t MOST_VEHICLES = 2;
constexpr std::uint32_t WIDTH = 1280;
constexpr std::uint32_t HEIGHT = 800;
/// How strongly a picture drawn smaller than it is shown is sharpened, from 0 to 1. The lowest tier does without.
constexpr float SHARPNESS = 0.35f;
/// How far from the camera shadows reach, in metres, at least and against the size of the vehicle.
constexpr float INDOOR_SHADOWS = 16.0f;
constexpr float OUTDOOR_SHADOWS = 40.0f;
constexpr float SHADOWS_PER_SIZE = 6.0f;
constexpr float WIDEST_STEER = 0.6f;
constexpr float LONGEST_STEP = 0.1f;
constexpr float TURN_PER_PIXEL = 0.007f;
constexpr float RISE_PER_PIXEL = 0.004f;
constexpr float ZOOM_PER_NOTCH = 0.10f;
/// How often the heat of the device is read, and how often the speed is told, in seconds.
constexpr float COOL_CHECK_SECONDS = 2.0f;
constexpr float REPORT_SECONDS = 0.1f;
constexpr float KILOMETRES_AN_HOUR = 3.6f;
constexpr float WATTS = 1000.0f;
constexpr float PERCENT = 100.0f;
constexpr float DEGREES = 180.0f / std::numbers::pi_v<float>;
constexpr float FASTEST_CRASH = 200.0f;
constexpr float DIPPED = 0.4f;
/// How far down a rider looks at the instruments between the handlebars, in radians, and one who steers a boat.
constexpr float RIDER_PITCH = 0.55f;
constexpr float HELM_PITCH = 0.20f;
/// How high the waves are where a boat is shown, in metres, by `Vehicles::Setting`.
constexpr std::array<float, static_cast<std::size_t>(Vehicles::Setting::COUNT)> SHOWN_WAVES{0.0f, 0.09f, 0.05f};
constexpr float MOST_WAVES = 1.0f;
constexpr float MOST_WIND = 14.0f;
/// How far above the waves the camera stays, in metres.
constexpr float CLEAR_OF_WAVES = 0.18f;

/// `name` with every character that a recipe cannot hold in a name as `_`, without its ending.
std::string partName(std::string_view name) {
    std::string stem(name.substr(0, name.rfind('.')));
    std::ranges::replace_if(
        stem,
        [](char letter) {
            const bool isPlain = (letter >= '0' && letter <= '9') || (letter >= 'A' && letter <= 'Z') ||
                                 (letter >= 'a' && letter <= 'z') || letter == '-' || letter == '_';
            return !isPlain;
        },
        '_');
    return stem;
}

bool isPart(std::string_view name) {
    return name.ends_with(".obj") || name.ends_with(".OBJ");
}

/// `values` as text, with spaces between.
template <typename... Values>
std::string listed(const Values&... values) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text.precision(6);
    std::string_view gap;
    ((text << std::exchange(gap, " ") << values), ...);
    return text.str();
}

std::optional<Vehicles::Setting> settingNamed(std::string_view name) {
    constexpr std::array<std::string_view, static_cast<std::size_t>(Vehicles::Setting::COUNT)> NAMES{
        "studio", "day", "night"};
    const auto found = std::ranges::find(NAMES, name);
    return found == NAMES.end() ? std::nullopt : std::optional(static_cast<Vehicles::Setting>(found - NAMES.begin()));
}

}  // namespace

CreatorScene::CreatorScene(std::unique_ptr<CreatorPortInterface> port, std::optional<Render::QualityTier> tier) :
        m_port(std::move(port)), m_tier(tier) {
}

std::unique_ptr<CreatorScene> CreatorScene::create(Junk::Runtime::MainSceneSetup& setup) {
    std::vector<std::string_view> arguments(setup.m_arguments.begin(), setup.m_arguments.end());
    std::optional<Render::QualityTier> tier;
    const auto option = std::ranges::find(arguments, QUALITY_OPTION);
    if (option != arguments.end()) {
        tier = option + 1 == arguments.end() ? std::nullopt : Render::parseQualityTier(option[1]);
        if (!tier.has_value()) {
            JUNK_LOG_ERROR(TAG, "optionsRejected: option=", QUALITY_OPTION, ", usage=--quality <low|medium|high>");
            return nullptr;
        }
        arguments.erase(option, option + 2);
    }
    std::unique_ptr<CreatorPortInterface> port = createPort(arguments);
    if (port == nullptr) {
        return nullptr;
    }
    setup.m_config.m_platform.m_title = TITLE;
    setup.m_config.m_platform.m_width = WIDTH;
    setup.m_config.m_platform.m_height = HEIGHT;
    setup.m_config.m_engine.m_gpuFrameTiming = true;
    return std::unique_ptr<CreatorScene>(new CreatorScene(std::move(port), tier));
}

void CreatorScene::fail(std::string_view reason) {
    JUNK_LOG_ERROR(TAG, "creatorFailed: reason=", reason);
    m_failed = true;
    m_port->report("failed", reason);
}

void CreatorScene::onLoad(SceneContext& context) {
    if (!createRenderer(context)) {
        fail("graphics");
    }
}

Junk::Runtime::LoadProgress CreatorScene::onLoadUpdate(SceneContext&) {
    return {.m_loaded = 1, .m_total = 1};
}

void CreatorScene::chooseTier(SceneContext& context) {
    const Junk::Platform::SurfaceSize screen = context.platform().surfaceSize();
    const Render::DeviceDescription device = Render::describeDevice(
        context.renderContext()->device().info(), Junk::Platform::systemMemoryBytes(), screen.m_width, screen.m_height);
    if (!m_tier.has_value()) {
        m_tier = Render::chooseQualityTier(device, Render::defaultDeviceTierTable());
    }
    JUNK_LOG_INFO(TAG, "qualityChosen: tier=", Render::qualityTierName(*m_tier), ", gpu=", device.m_gpu);
    m_port->report("tier", Render::qualityTierName(*m_tier));
}

bool CreatorScene::createRenderer(SceneContext& context) {
    Junk::Rhi::RenderContext* const graphics = context.renderContext();
    if (graphics == nullptr) {
        return false;
    }
    chooseTier(context);
    const Junk::Platform::SurfaceSize screen = context.platform().surfaceSize();
    const Render::QualitySettings quality = Render::qualitySettings(*m_tier, screen.m_width, screen.m_height);
    Render::ForwardRendererConfig config{
        .m_colorFormat = graphics->swapchain()->format(),
        .m_toneMapping = Render::ToneMapping::ACES_FITTED,
        .m_sampleCount = 4};
    m_renderer = Render::ForwardRenderer::create(graphics->device(), config);
    if (m_renderer == nullptr) {
        config.m_sampleCount = 1;
        m_renderer = Render::ForwardRenderer::create(graphics->device(), config);
    }
    m_graph = Render::SceneGraph::create(MOST_ENTITIES);
    m_postProcess = Render::PostProcessChain::create(
        graphics->device(),
        {.m_colorFormat = config.m_colorFormat,
         .m_upscaler = Junk::Upscale::UpscalePostProcessor::create(
             {.m_sharpness = *m_tier == Render::QualityTier::LOW ? 0.0f : SHARPNESS})},
        {});
    if (m_renderer == nullptr || m_graph == nullptr || m_postProcess == nullptr ||
        !m_renderer->setLodSettings({.m_maxScreenError = quality.m_lodBias, .m_fadeBand = 0.0f}) ||
        !m_renderer->setShadingSettings(quality.m_shading)) {
        return false;
    }
    m_screenError = quality.m_lodBias;
    m_renderer->setOccluderLimit(quality.m_occluderLimit);
    m_picture = PictureKeeper(quality.m_renderScale);
    const std::optional<Render::Entity> camera = m_graph->createEntity();
    m_cameraEntity = camera.value_or(Render::Entity{});
    m_showroom = Vehicles::Showroom::create(
        *m_renderer,
        *m_graph,
        m_place,
        {.m_shadowTexels = quality.m_shadows.m_cascadeResolution, .m_shadowDistance = INDOOR_SHADOWS});
    m_kit = Vehicles::VehicleKit::create(*m_renderer, *m_graph, *m_tier, MOST_VEHICLES);
    return camera.has_value() && m_showroom != nullptr && m_kit != nullptr;
}

void CreatorScene::onEnter(SceneContext&) {
    if (!m_failed) {
        m_port->report("entered", "");
    }
}

void CreatorScene::take(const BroughtFile& file) {
    if (isPart(file.m_name)) {
        std::optional<Vehicles::ShapeMesh> shape = Vehicles::readPart(file.m_text);
        if (!shape.has_value()) {
            m_port->report("refused", file.m_name);
            return;
        }
        const std::string name = partName(file.m_name);
        m_kit->addPart(name, std::move(*shape));
        m_shown.reset();
        m_port->report("part", name);
        return;
    }
    const std::optional<Vehicles::VehicleRecipe> recipe = Vehicles::parseRecipe(file.m_text);
    if (!recipe.has_value()) {
        m_port->report("refused", file.m_name);
        return;
    }
    m_recipe = *recipe;
    m_port->report("recipe", Vehicles::recipeText(m_recipe));
}

void CreatorScene::fit(std::string_view name, float mount) {
    const float last = static_cast<float>(Vehicles::Mount::COUNT) - 1.0f;
    auto& parts = m_recipe.m_ownParts;
    auto place = std::ranges::find(parts, name, &Vehicles::OwnPart::m_name);
    if (place == parts.end()) {
        place = std::ranges::find(parts, std::string{}, &Vehicles::OwnPart::m_name);
    }
    if (place == parts.end()) {
        m_port->report("refused", name);
        return;
    }
    *place = {.m_name = std::string(name), .m_mount = static_cast<Vehicles::Mount>(std::clamp(mount, 0.0f, last))};
}

void CreatorScene::unfit(std::string_view name) {
    for (Vehicles::OwnPart& part : m_recipe.m_ownParts) {
        if (part.m_name == name) {
            part = {};
        }
    }
}

void CreatorScene::open(std::string_view name, float share) {
    constexpr std::array<std::pair<std::string_view, Part>, 7> PARTS{{
        {"doors", Part::DOOR_FRONT_LEFT},
        {"doors", Part::DOOR_FRONT_RIGHT},
        {"doors", Part::DOOR_REAR_LEFT},
        {"doors", Part::DOOR_REAR_RIGHT},
        {"bonnet", Part::BONNET},
        {"boot", Part::BOOT},
        {"boot", Part::BOOT_RIGHT},
    }};
    for (const auto& [word, part] : PARTS) {
        if (word == name) {
            m_vehicle->open(part, share);
        }
    }
}

void CreatorScene::light(std::string_view name, float amount) {
    using Lights = Vehicles::VehicleLights;
    constexpr std::array<std::pair<std::string_view, bool Lights::*>, 6> SWITCHES{{
        {"brake", &Lights::m_brake},
        {"reverse", &Lights::m_reverse},
        {"left", &Lights::m_left},
        {"right", &Lights::m_right},
        {"work", &Lights::m_work},
        {"beacons", &Lights::m_beacons},
    }};
    if (name == "head") {
        m_lights.m_head = std::clamp(amount, 0.0f, 1.0f);
        return;
    }
    const auto found = std::ranges::find(SWITCHES, name, &std::pair<std::string_view, bool Lights::*>::first);
    if (found != SWITCHES.end()) {
        m_lights.*(found->second) = amount > 0.0f;
    }
}

void CreatorScene::zoom(float factor) {
    if (m_track != nullptr) {
        m_track->camera().zoom(factor);
    } else {
        m_camera.zoom(factor);
    }
}

void CreatorScene::orbit(float yaw, float pitch) {
    if (m_track != nullptr) {
        m_track->camera().orbit(yaw, pitch);
    } else {
        m_camera.orbit(yaw, pitch);
    }
}

bool CreatorScene::isOnWater() const {
    return m_vehicle != nullptr && isAfloat(m_vehicle->frame().m_style);
}

Vehicles::Ground CreatorScene::ground() const {
    return m_vehicle == nullptr ? Vehicles::Ground::FLOOR : groundOf(Driving::trackPlaceOf(m_vehicle->frame().m_style));
}

void CreatorScene::showWeather() {
    m_lake.setWeather(
        m_track != nullptr ? m_weather
                           : Water::Weather{.m_waves = SHOWN_WAVES[static_cast<std::size_t>(m_showroom->setting())]});
}

void CreatorScene::showPlace() {
    const bool isOutdoors = m_track != nullptr || m_place != Vehicles::Setting::STUDIO;
    const Vehicles::Setting place = isOutdoors ? std::max(m_place, Vehicles::Setting::DAY) : m_place;
    if (isOnWater() && m_water == nullptr) {
        m_water = Water::WaterSurface::create(*m_renderer, *m_graph, *m_tier);
        if (m_water == nullptr) {
            fail("graphics");
            return;
        }
    }
    if ((place != m_showroom->setting() || ground() != m_showroom->ground()) && !m_showroom->show(place, ground())) {
        fail("graphics");
        return;
    }
    if (m_water != nullptr) {
        const bool isWide = ground() == Vehicles::Ground::LAKE && isOutdoors;
        m_water->setLook({.m_haze = isWide ? Vehicles::COUNTRY_HAZE : 0.0f});
        m_water->show(isOnWater());
    }
    showWeather();
    showShadows();
    if (m_track == nullptr) {
        m_showroom->follow({});
    }
}

void CreatorScene::showShadows() {
    const Junk::Core::Aabb space = m_vehicle == nullptr ? Junk::Core::Aabb{} : m_vehicle->frame().extent();
    const float size = std::max({space.max.x, space.max.z, -space.min.z, Vehicles::ShowroomSettings{}.m_size});
    m_showroom->setSettings(
        {.m_shadowTexels = Render::qualitySettings(*m_tier, 0, 0).m_shadows.m_cascadeResolution,
         .m_shadowDistance = std::max(m_track != nullptr ? OUTDOOR_SHADOWS : INDOOR_SHADOWS, SHADOWS_PER_SIZE * size),
         .m_size = size});
}

void CreatorScene::enterTrack() {
    if (m_track != nullptr) {
        return;
    }
    m_track = TestTrack::create(*m_renderer, *m_graph, *m_kit, *m_vehicle, m_lake);
    if (m_track == nullptr) {
        fail("track");
        return;
    }
    m_track->setDamage(m_damage);
    showPlace();
    m_port->report("track", "1");
}

void CreatorScene::leaveTrack() {
    if (m_track == nullptr) {
        return;
    }
    m_track.reset();
    m_vehicle->repair();
    m_lake.wakes().clear();
    m_lake.spray().clear();
    showPlace();
    m_port->report("track", "0");
}

void CreatorScene::crash(std::string_view kind, float kilometresAnHour) {
    const std::optional<CrashKind> known = crashKind(kind);
    if (!known.has_value()) {
        JUNK_LOG_WARN(TAG, "crashRejected: kind=", kind);
        return;
    }
    enterTrack();
    const float speed = std::clamp(kilometresAnHour, 0.0f, FASTEST_CRASH) / KILOMETRES_AN_HOUR;
    if (m_track != nullptr && !m_track->crash(*known, speed)) {
        fail("track");
    }
}

void CreatorScene::obey(SceneContext& context, const CreatorCommand& command) {
    const auto number = [&](std::size_t index) { return static_cast<float>(command.m_numbers[index]); };
    switch (command.m_verb) {
        case CommandVerb::NEW:
            m_recipe = {};
            m_port->report("recipe", Vehicles::recipeText(m_recipe));
            break;
        case CommandVerb::SET:
            if (!Vehicles::setRecipeValue(m_recipe, command.m_name, command.m_numbers[0])) {
                JUNK_LOG_WARN(TAG, "setRejected: name=", command.m_name);
            }
            break;
        case CommandVerb::FIT:
            fit(command.m_name, number(0));
            break;
        case CommandVerb::UNFIT:
            unfit(command.m_name);
            break;
        case CommandVerb::OPEN:
            open(command.m_name, number(0));
            break;
        case CommandVerb::LIGHT:
            light(command.m_name, number(0));
            break;
        case CommandVerb::STEER:
            m_steer = std::clamp(number(0), -1.0f, 1.0f);
            break;
        case CommandVerb::PLACE:
            if (const std::optional<Vehicles::Setting> place = settingNamed(command.m_name); place.has_value()) {
                m_place = *place;
                showPlace();
            }
            break;
        case CommandVerb::VIEW:
            if (const std::optional<VehicleView> view = vehicleView(command.m_name); view.has_value()) {
                m_camera.show(*view);
            }
            break;
        case CommandVerb::ORBIT:
            orbit(number(0), number(1));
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
                m_picture.choose(*wish);
            }
            break;
        case CommandVerb::DETAIL: {
            const float last = static_cast<float>(Vehicles::LEVEL_COUNT);
            const auto wanted = static_cast<std::size_t>(std::clamp(number(0), 0.0f, last));
            m_detail = wanted == 0 ? std::nullopt : std::optional(wanted - 1);
            break;
        }
        case CommandVerb::TRACK:
            if (number(0) > 0.0f) {
                enterTrack();
            } else {
                leaveTrack();
            }
            break;
        case CommandVerb::CRASH:
            crash(command.m_name, number(0));
            break;
        case CommandVerb::PEDALS:
            if (m_track != nullptr) {
                m_track->input().setExtra(
                    {.m_throttle = number(0),
                     .m_steer = number(1),
                     .m_handBrake = number(2),
                     .m_climb = number(3),
                     .m_slide = number(4)});
            }
            break;
        case CommandVerb::PACE:
            if (m_track != nullptr) {
                m_track->setPace(number(0));
            }
            break;
        case CommandVerb::DAMAGE:
            m_damage = number(0);
            if (m_track != nullptr) {
                m_track->setDamage(m_damage);
            }
            break;
        case CommandVerb::WEATHER:
            m_weather.m_waves = std::clamp(number(0), 0.0f, MOST_WAVES);
            m_weather.m_wind = {std::clamp(number(1), 0.0f, MOST_WIND), 0.0f, 0.0f};
            showWeather();
            break;
        case CommandVerb::REPAIR:
            if (m_track == nullptr) {
                m_vehicle->repair();
            } else if (!m_track->restart()) {
                fail("track");
            }
            break;
        case CommandVerb::SAVE:
            m_port->report("recipe", Vehicles::recipeText(m_recipe));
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
                    orbit(-moved.x * TURN_PER_PIXEL, moved.y * RISE_PER_PIXEL);
                }
                m_dragFrom = Vec2{move->m_x, move->m_y};
            }
        } else if (const auto* wheel = std::get_if<Junk::Platform::MouseWheelEvent>(&event)) {
            zoom(std::exp(-wheel->m_deltaY * ZOOM_PER_NOTCH));
        }
    }
}

void CreatorScene::showRecipe(float seconds) {
    m_sinceBuild += seconds;
    if (m_shown == m_recipe || m_sinceBuild < m_buildSeconds) {
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    const bool isFirst = m_vehicle == nullptr;
    if (isFirst) {
        m_vehicle = m_kit->vehicle(m_recipe);
    }
    if (m_vehicle == nullptr || (!isFirst && !m_vehicle->show(m_recipe)) || (m_track != nullptr && !m_track->renew())) {
        fail("vehicle");
        return;
    }
    m_buildSeconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
    m_sinceBuild = 0.0f;
    m_shown = m_recipe;
    if (ground() != m_showroom->ground()) {
        showPlace();
    } else {
        showShadows();
    }
    m_camera.setExhibit(exhibit());
    reportFacts();
    if (isFirst) {
        m_camera.show(VehicleView::WHOLE);
        m_camera.advance(-1.0f);
        m_port->report("ready", "");
    }
}

void CreatorScene::reportFacts() {
    const Vehicles::VehicleFrame& frame = m_vehicle->frame();
    const Junk::Core::Aabb space = frame.extent();
    m_port->report(
        "facts",
        listed(
            frame.m_nose - frame.m_tail,
            2.0f * space.max.x,
            space.max.y,
            frame.wheelbase(),
            Driving::massOf(m_recipe),
            Driving::powerOf(m_recipe) / WATTS,
            std::round(Driving::topSpeedOf(m_recipe, frame) * KILOMETRES_AN_HOUR),
            frame.m_boat.m_mainSail.m_area + frame.m_boat.m_jib.m_area));
    m_reportedDetail.reset();
}

void CreatorScene::keepDetail(float displayScale) {
    const float hidden = hiddenError(m_screenError, displayScale * m_picture.scale(), m_track != nullptr);
    const float error = m_detail.has_value() ? m_vehicle->screenErrorFor(*m_detail) : hidden;
    static_cast<void>(m_renderer->setLodSettings({.m_maxScreenError = error, .m_fadeBand = 0.0f}));
    const std::size_t level = m_vehicle->level();
    const std::pair detail{level, m_vehicle->triangles()[level]};
    if (m_reportedDetail != detail) {
        m_reportedDetail = detail;
        m_port->report("detail", listed(level + 1, detail.second));
    }
}

Exhibit CreatorScene::exhibit() const {
    const Vehicles::VehicleFrame& frame = m_vehicle->frame();
    const Junk::Core::Aabb space = frame.extent();
    const bool isSteered = isBoat(frame.m_style) || isAircraft(frame.m_style);
    return {
        .m_nose = space.max.z,
        .m_tail = space.min.z,
        .m_halfWidth = space.max.x,
        .m_height = std::max(space.max.y, m_vehicle->boundsOf(Part::MIRROR_LEFT).max.y),
        .m_wheel = frame.wheelMiddle(0, true),
        .m_wheelRadius = frame.frontAxle().m_wheelRadius,
        .m_driver = m_vehicle->rig().m_driver,
        .m_driverShare = isSteered ? 1.0f : Exhibit{}.m_driverShare,
        .m_driverPitch = isCycle(frame.m_style) ? RIDER_PITCH
                         : isSteered            ? HELM_PITCH
                                                : Exhibit{}.m_driverPitch,
        .m_engine = m_vehicle->boundsOf(Part::ENGINE)};
}

void CreatorScene::applyLights() {
    if (isBoat(m_vehicle->frame().m_style)) {
        m_vehicle->setLights({});
        return;
    }
    const bool isFlown = isAircraft(m_vehicle->frame().m_style);
    Vehicles::VehicleLights lights = m_lights;
    if (isFlown) {
        lights = {.m_head = m_lights.m_head, .m_beacons = m_lights.m_beacons || m_track != nullptr};
    } else if (m_track != nullptr) {
        const Driving::Controls controls = m_track->controls();
        const float speed = m_track->car().speed();
        lights.m_brake = lights.m_brake || controls.m_throttle * speed < 0.0f || controls.m_handBrake > 0.0f;
        lights.m_reverse = lights.m_reverse || m_track->car().gear() < 0;
    }
    const bool isNight = m_showroom->setting() == Vehicles::Setting::NIGHT;
    if (isNight && (isFlown || m_track != nullptr)) {
        lights.m_head = std::max(lights.m_head, isFlown ? 1.0f : DIPPED);
    }
    lights.m_castsBeam = isNight && lights.m_head > 0.0f && *m_tier != Render::QualityTier::LOW;
    m_vehicle->setLights(lights);
}

void CreatorScene::drive(const Junk::Runtime::FrameUpdate& update) {
    const Vehicles::PartSet torn = m_track->advance(update.m_events, update.deltaSeconds());
    if (torn != 0) {
        m_port->report("torn", listed(torn));
    }
    m_showroom->follow(m_track->middle());
    m_sinceReport += update.deltaSeconds();
    if (m_sinceReport >= REPORT_SECONDS) {
        m_sinceReport = 0.0f;
        const Driving::DrivenVehicle& car = m_track->car();
        m_port->report(
            "speed", listed(std::round(std::abs(car.speed()) * KILOMETRES_AN_HOUR), car.gear(), car.engineRpm()));
        m_port->report("down", car.isDown() ? "1" : "0");
        if (isAircraft(m_vehicle->frame().m_style)) {
            m_port->report("flight", listed(std::round(car.height()), std::round(PERCENT * car.throttle())));
        }
        if (isOnWater()) {
            const Vec3 wind = m_lake.wind();
            const Vec3 seen = rotate(conjugate(m_track->camera().transform().rotation), wind);
            m_port->report("wind", listed(std::round(DEGREES * std::atan2(seen.x, -seen.z)), length(wind)));
        }
        const Driving::EngineCondition& engine = car.engine();
        m_port->report(
            "engine",
            listed(
                std::round(PERCENT * (1.0f - engine.m_damage)),
                std::round(engine.m_temperature),
                engine.m_isOverheated ? 1 : 0));
    }
}

void CreatorScene::keepPace(SceneContext& context, const Junk::Runtime::FrameUpdate& update) {
    m_picture.advance(update.m_delta, context.gpuFrameTime());
    m_sinceCool += update.deltaSeconds();
    if (m_sinceCool > COOL_CHECK_SECONDS) {
        m_sinceCool = 0.0f;
        m_picture.setPowerLimits(Junk::Runtime::powerLimits(Junk::Platform::readPowerStatus()));
    }
}

void CreatorScene::onUpdate(SceneContext& context, const Junk::Runtime::FrameUpdate& update) {
    if (m_failed) {
        return;
    }
    m_seconds = std::clamp(update.deltaSeconds(), 0.0f, LONGEST_STEP);
    while (const std::optional<BroughtFile> file = m_port->nextFile()) {
        take(*file);
    }
    showRecipe(update.deltaSeconds());
    while (!m_failed) {
        const std::optional<std::string> line = m_port->nextCommand();
        if (!line.has_value()) {
            break;
        }
        if (const std::optional<CreatorCommand> command = parseCommand(*line); command.has_value()) {
            obey(context, *command);
        } else {
            JUNK_LOG_WARN(TAG, "commandRejected: line=", *line);
        }
    }
    if (m_failed) {
        return;
    }
    drag(update);
    keepPace(context, update);
    if (m_track != nullptr) {
        drive(update);
    }
    if (m_track == nullptr && isOnWater()) {
        m_lake.advance(m_seconds);
    }
    applyLights();
    m_camera.orbit(m_spin * m_seconds, 0.0f);
    m_camera.advance(m_seconds);
}

bool CreatorScene::drawWater(const Vec3& middle, const Driving::BoatsInWater& boats) {
    const std::size_t kept = std::min(boats.m_openings.size(), Water::WaterSurface::MOST_OPENINGS);
    const std::size_t seen = std::min(boats.m_mirrors.size(), Water::WaterSurface::MOST_MIRRORS);
    return m_water->update(
        m_lake, middle, std::span(boats.m_openings).first(kept), std::span(boats.m_mirrors).first(seen));
}

void CreatorScene::onRender(SceneContext& context, const Junk::Runtime::RenderFrame& frame) {
    if (m_failed || m_vehicle == nullptr || frame.m_target.isNull()) {
        return;
    }
    const Junk::Platform::SurfaceSize size = frame.logicalSize();
    const float height = static_cast<float>(size.m_height) * m_picture.scale();
    m_aspect = static_cast<float>(size.m_width) / static_cast<float>(size.m_height);
    m_camera.setPicture(m_aspect, m_area);
    static_cast<void>(m_postProcess->setRenderScale(m_picture.scale()));
    const bool isDriven = m_track != nullptr;
    Junk::Core::Transform stand = isDriven ? m_track->camera().transform() : m_camera.transform();
    const Render::Camera lens = isDriven ? m_track->camera().lens() : m_camera.lens();
    if (isDriven) {
        m_track->setClearWidth((m_area.m_right - m_area.m_left) * m_aspect);
        const float distance = length(m_track->middle() - stand.translation);
        stand.translation = slidIntoArea(stand, distance, lens.verticalFovRadians, m_aspect, m_area);
    }
    if (isOnWater()) {
        const float water = m_lake.at(stand.translation.x, stand.translation.z).m_height;
        stand.translation.y = std::max(stand.translation.y, water + CLEAR_OF_WAVES);
    }
    m_renderer->setExposure(isDriven ? 1.0f : m_camera.exposure());
    m_graph->setLocalTransform(m_cameraEntity, stand);
    static_cast<void>(m_graph->setComponent(m_cameraEntity, lens));
    Driving::BoatsInWater boats;
    if (isDriven) {
        m_track->draw(height);
        m_track->gather(boats);
    } else {
        const Vehicles::VehicleFrame& measures = m_vehicle->frame();
        const Junk::Core::Transform body = isOnWater() ? Driving::ridingOn(m_lake, measures) : Junk::Core::Transform{};
        const Vehicles::VehiclePlace place = Vehicles::levelPlace(measures, body, m_steer * WIDEST_STEER);
        m_vehicle->update(
            m_seconds, place, stand.translation, 0.5f * height / std::tan(0.5f * lens.verticalFovRadians));
        if (isOnWater()) {
            boats.add(*m_vehicle, place);
        }
    }
    if (isOnWater() && !drawWater(isDriven ? m_track->middle() : Vec3{}, boats)) {
        fail("graphics");
        return;
    }
    keepDetail(context.platform().displayScale());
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
    if (const Render::PostProcessResult shown = m_postProcess->end(); !shown) {
        JUNK_LOG_ERROR(TAG, "renderFailed: step=postProcess, error=", static_cast<int>(shown.error()));
    }
}

void CreatorScene::onExit(SceneContext&) {
}

void CreatorScene::onUnload(SceneContext&) {
    m_track.reset();
    m_vehicle.reset();
    m_kit.reset();
    m_water.reset();
    m_showroom.reset();
    m_graph.reset();
    m_postProcess.reset();
    m_renderer.reset();
}

}  // namespace MakersDozen::VehicleCreator
