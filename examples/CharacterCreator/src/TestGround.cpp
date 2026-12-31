#include "TestGround.h"

#include <algorithm>
#include <chrono>
#include <numbers>
#include <optional>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::CharacterCreator {

namespace {

namespace Physics = Junk::Physics;
using Junk::Core::Vec3;
using Junk::Platform::GamepadAxis;
using Junk::Platform::GamepadButton;
using Junk::Platform::Key;
using Junk::Platform::MouseButton;

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::uint32_t MOST_BODIES = 512;
/// How far away shadows still fall, in metres, and how large what casts them is.
constexpr float SHADOW_DISTANCE = 14.0f;
constexpr float SHADOW_SIZE = 2.0f;
/// How quickly a stick turns the camera at most, in radians a second.
constexpr float LOOKS_ASIDE = 2.6f;
constexpr float LOOKS_UP = 1.4f;
constexpr float HALF_TURN = std::numbers::pi_v<float>;
/// How far away shadows fall while the character drives, against the size of its vehicle, in metres.
constexpr float DRIVING_SHADOWS = 40.0f;
constexpr float SHADOWS_PER_SIZE = 6.0f;
/// How far under water the feet of someone are who fell in, in metres.
constexpr float FELL_IN = 0.35f;
/// How far the camera stays above the water, in metres.
constexpr float CLEAR_OF_WAVES = 0.18f;
/// From where on a control counts as pressed.
constexpr float PRESSED = 0.5f;
/// How far ahead and how high up someone on foot looks, in metres.
constexpr float LOOKS_AHEAD = 8.0f;
constexpr float EYE_LEVEL = 1.5f;

}  // namespace

TestGround::TestGround(const Surroundings& surroundings, std::shared_ptr<const Roaming::RoamingMotion> motion) :
        m_surroundings(surroundings),
        m_motion(std::move(motion)),
        m_settings{.m_shadowDistance = SHADOW_DISTANCE, .m_size = SHADOW_SIZE},
        m_cut(surroundings.m_port),
        m_guides({surroundings.m_renderer, surroundings.m_shaders, surroundings.m_scene, surroundings.m_port}),
        m_steps(Junk::Runtime::FixedStepAccumulator::create({})) {
}

TestGround::~TestGround() {
    m_weapon.reset();
    m_vehicle.reset();
    m_surroundings.m_animator.stopSteering();
    m_surroundings.m_animator.setLooksAround(true);
    m_surroundings.m_animator.setPlace({});
}

std::unique_ptr<TestGround> TestGround::create(
    const Surroundings& surroundings,
    std::shared_ptr<const Roaming::RoamingMotion> motion,
    const Creator::BodyShape& body,
    const Roaming::Bearing& bearing,
    const std::optional<Vehicles::VehicleRecipe>& vehicle) {
    std::unique_ptr<TestGround> ground(new TestGround(surroundings, std::move(motion)));
    ground->m_place = Vehicles::Showroom::create(
        surroundings.m_renderer, surroundings.m_scene, Vehicles::Setting::DAY, ground->m_settings);
    ground->m_world = Physics::PhysicsWorld::create({.m_maxBodies = MOST_BODIES});
    ground->m_input = Roaming::RoamerInput::create();
    if (ground->m_place == nullptr || ground->m_world == nullptr || ground->m_input == nullptr ||
        !ground->m_steps.has_value() || !ground->bindActions()) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=device");
        return nullptr;
    }
    ground->m_course = Driving::Course::create(surroundings.m_renderer, surroundings.m_scene, *ground->m_world);
    if (ground->m_course == nullptr) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=course");
        return nullptr;
    }
    ground->m_vehicle = VehiclePlay::create(
        {surroundings.m_renderer,
         surroundings.m_scene,
         surroundings.m_tier,
         surroundings.m_space,
         surroundings.m_animator,
         surroundings.m_model,
         surroundings.m_port,
         *ground->m_world,
         *ground->m_course,
         ground->m_camera,
         ground->m_cut,
         surroundings.m_figure});
    ground->m_weapon = std::make_unique<WeaponPlay>(WeaponPlay::Surroundings{
        surroundings.m_port,
        surroundings.m_items,
        surroundings.m_animator,
        surroundings.m_model,
        *ground->m_world,
        *ground->m_course});
    ground->m_seat = std::make_unique<SeatPlay>(SeatPlay::Surroundings{
        surroundings.m_port, surroundings.m_space, surroundings.m_animator, surroundings.m_figure});
    ground->m_fall = FallPlay::create(
        {surroundings.m_port, surroundings.m_space, surroundings.m_library, surroundings.m_animator, *ground->m_world});
    if (ground->m_vehicle == nullptr || ground->m_fall == nullptr || !ground->m_vehicle->bring(vehicle) ||
        !ground->setBody(body, bearing) || !ground->layOut()) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=vehicle");
        return nullptr;
    }
    return ground;
}

bool TestGround::layOut() {
    const GroundPlan& plan = m_vehicle->plan();
    if (!m_place->show(Vehicles::Setting::DAY, Driving::groundOf(plan.m_place))) {
        return false;
    }
    showShadows();
    m_roamer->moveTo(plan.m_start);
    m_camera = {};
    m_weapon->layOut(plan.m_table, plan.m_targets);
    m_seat->layOut(plan.m_obstacles);
    return true;
}

bool TestGround::bindActions() {
    Junk::Input::ActionMap& actions = m_input->actions();
    for (const auto& [action, name] :
         {std::pair{&m_actions.m_use, "use"},
          std::pair{&m_actions.m_stow, "stow"},
          std::pair{&m_actions.m_aim, "aim"},
          std::pair{&m_actions.m_strike, "strike"},
          std::pair{&m_actions.m_strikeAiming, "strikeAiming"},
          std::pair{&m_actions.m_fall, "fall"}}) {
        const std::optional<Junk::Input::ActionId> added = actions.addAction(name, Junk::Input::ActionKind::BUTTON);
        if (!added.has_value()) {
            return false;
        }
        *action = *added;
    }
    return actions.bind(m_actions.m_use, Junk::Input::KeyBinding{Key::E}) &&
           actions.bind(m_actions.m_use, Junk::Input::GamepadButtonBinding{GamepadButton::WEST}) &&
           actions.bind(m_actions.m_stow, Junk::Input::KeyBinding{Key::Q}) &&
           actions.bind(m_actions.m_stow, Junk::Input::GamepadButtonBinding{GamepadButton::NORTH}) &&
           actions.bind(m_actions.m_aim, Junk::Input::MouseButtonBinding{MouseButton::RIGHT}) &&
           actions.bind(m_actions.m_aim, Junk::Input::GamepadAxisBinding{GamepadAxis::LEFT_TRIGGER}) &&
           actions.bind(m_actions.m_strike, Junk::Input::KeyBinding{Key::F}) &&
           actions.bind(m_actions.m_strike, Junk::Input::GamepadAxisBinding{GamepadAxis::RIGHT_TRIGGER}) &&
           actions.bind(m_actions.m_strikeAiming, Junk::Input::MouseButtonBinding{MouseButton::LEFT}) &&
           actions.bind(m_actions.m_fall, Junk::Input::KeyBinding{Key::X}) &&
           actions.bind(m_actions.m_fall, Junk::Input::GamepadButtonBinding{GamepadButton::DPAD_DOWN});
}

WeaponWish TestGround::weaponWish() {
    const Junk::Input::ActionMap& actions = m_input->actions();
    const auto isPressed = [&](Junk::Input::ActionId action) { return actions.value(action) > PRESSED; };
    const bool aims = isPressed(m_actions.m_aim) || m_wish.m_aims;
    return {
        .m_uses = actions.wasPressed(m_actions.m_use) || std::exchange(m_wish.m_uses, false),
        .m_stows = actions.wasPressed(m_actions.m_stow) || std::exchange(m_wish.m_stows, false),
        .m_aims = aims,
        .m_strikes = isPressed(m_actions.m_strike) || (aims && isPressed(m_actions.m_strikeAiming)) ||
                     m_wish.m_strikes || std::exchange(m_hasStruck, false)};
}

bool TestGround::setBody(const Creator::BodyShape& body, const Roaming::Bearing& bearing) {
    Creator::Animator& animator = m_surroundings.m_animator;
    const Junk::Animation::Standing standing = m_roamer == nullptr ? Junk::Animation::Standing{} : m_roamer->standing();
    m_cut.cancel();
    animator.stopSteering();
    m_roamer.reset();
    m_height = body.m_height;
    m_roamer = Roaming::Roamer::create(
        m_motion,
        *m_world,
        {.m_legLength = animator.legLength(),
         .m_height = body.m_height,
         .m_bearing = bearing,
         .m_climbs = Physics::ALL_LAYERS & ~(1U << VehiclePlay::LAYER) & ~(1U << VehiclePlay::LOOSE_LAYER),
         .m_layer = FallPlay::ON_FOOT_LAYER},
        standing);
    if (m_roamer == nullptr) {
        return false;
    }
    m_vehicle->setBody(*m_roamer);
    m_seat->leaveAtOnce();
    m_fall->setBody(body, m_surroundings.m_model.soles().ground());
    return true;
}

void TestGround::setShadowTexels(std::uint32_t texels) {
    if (std::exchange(m_settings.m_shadowTexels, texels) != texels) {
        m_place->setSettings(m_settings);
    }
}

void TestGround::showShadows() {
    const Junk::Core::Aabb space = m_vehicle->frame().extent();
    const float size = std::max({space.max.x, space.max.z, -space.min.z, SHADOW_SIZE});
    const float distance = m_vehicle->isDriven() ? std::max(DRIVING_SHADOWS, SHADOWS_PER_SIZE * size) : SHADOW_DISTANCE;
    if (distance != m_settings.m_shadowDistance || size != m_settings.m_size) {
        m_settings.m_shadowDistance = distance;
        m_settings.m_size = size;
        m_place->setSettings(m_settings);
    }
}

void TestGround::setPicture(const PictureSize& picture) noexcept {
    m_picture = picture;
}

void TestGround::steer(float aside, float ahead) noexcept {
    m_controls.m_way = {std::clamp(aside, -1.0f, 1.0f), std::clamp(ahead, -1.0f, 1.0f)};
}

void TestGround::press(std::string_view name, bool isDown) noexcept {
    if (name == "run") {
        m_controls.m_runs = isDown;
    } else if (name == "crouch") {
        m_controls.m_crouches = isDown;
    } else if (name == "jump") {
        m_controls.m_jumps = isDown;
        m_hasTapped = m_hasTapped || isDown;
    } else if (name == "use") {
        m_wish.m_uses = m_wish.m_uses || isDown;
    } else if (name == "stow") {
        m_wish.m_stows = m_wish.m_stows || isDown;
    } else if (name == "aim") {
        m_wish.m_aims = isDown;
    } else if (name == "strike") {
        m_wish.m_strikes = isDown;
        m_hasStruck = m_hasStruck || isDown;
    } else if (name == "fall") {
        m_hasTripped = m_hasTripped || isDown;
    } else if (name == "faster") {
        m_goesFaster = isDown;
    } else if (name == "slower") {
        m_goesSlower = isDown;
    } else if (name == "brake") {
        m_brakes = isDown;
    }
}

bool TestGround::restart(const std::optional<Vehicles::VehicleRecipe>& vehicle) {
    m_cut.cancel();
    m_fall->stop(*m_roamer);
    m_surroundings.m_animator.stopSteering();
    m_weapon->putAside(false);
    if (!m_vehicle->bring(vehicle) || !layOut()) {
        return false;
    }
    m_vehicle->setBody(*m_roamer);
    return true;
}

void TestGround::moveOnFoot(const WeaponWish& weapon, bool trips, float seconds) {
    if (m_fall->isFalling()) {
        m_fall->advance(seconds, *m_roamer);
        leaveWater(m_fall->place().m_position);
        return;
    }
    const Roaming::RoamWish asked = m_input->wish(m_camera.onFoot().heading());
    if (m_seat->isTaken()) {
        m_roamer->advance(seconds, m_seat->steer(asked, weapon.m_uses, *m_roamer, seconds));
        return;
    }
    const bool sits = weapon.m_uses && !m_vehicle->isWithinReach() && m_seat->isWithinReach();
    WeaponWish forWeapon = weapon;
    forWeapon.m_uses = weapon.m_uses && !m_vehicle->isWithinReach() && !sits;
    const Roaming::RoamWish armed = m_weapon->steer(asked, forWeapon, *m_roamer, m_camera.onFoot(), seconds);
    const Roaming::RoamWish wish =
        m_vehicle->steer(m_seat->steer(armed, sits, *m_roamer, seconds), weapon.m_uses, *m_roamer, seconds);
    if (m_vehicle->isRidden()) {
        return;
    }
    m_roamer->advance(seconds, wish);
    leaveWater(m_roamer->standing().m_place);
    m_fall->steer(trips && !m_surroundings.m_items.isMoving(), *m_roamer);
    if (m_fall->isFalling()) {
        m_seat->leaveAtOnce();
    }
}

void TestGround::leaveWater(const Vec3& feet) {
    if (const std::optional<float> water = m_vehicle->waterAt(feet); water.has_value() && feet.y < *water - FELL_IN) {
        m_cut.to([this] {
            m_fall->stop(*m_roamer);
            m_roamer->moveTo(m_vehicle->plan().m_start);
            m_camera.onFoot().goBehind(m_vehicle->plan().m_start.m_heading);
        });
    }
}

void TestGround::advance(std::span<const Junk::Platform::Event> events, float seconds) {
    m_input->update(events);
    Roaming::RoamControls controls = m_controls;
    controls.m_jumps = controls.m_jumps || std::exchange(m_hasTapped, false);
    m_input->setExtra(controls);
    const Junk::Core::Vec2 look = m_input->controls().m_look * seconds;
    if (look.x != 0.0f || look.y != 0.0f) {
        m_camera.orbit(-LOOKS_ASIDE * look.x, -LOOKS_UP * look.y);
    }
    m_cut.advance(seconds);
    m_seconds = seconds;
    const WeaponWish weapon = weaponWish();
    const bool trips = m_input->actions().wasPressed(m_actions.m_fall) || std::exchange(m_hasTripped, false);
    const bool wasRidden = m_vehicle->isRidden();
    if (!wasRidden) {
        moveOnFoot(weapon, trips, seconds);
    }
    const bool hovers = Vehicles::isHelicopter(m_vehicle->frame().m_style);
    const float pedals = (m_goesFaster ? 1.0f : 0.0f) - (m_goesSlower ? 1.0f : 0.0f);
    m_vehicle->drive(
        events,
        {.m_throttle = hovers ? m_controls.m_way.y : pedals,
         .m_steer = -m_controls.m_way.x,
         .m_handBrake = m_brakes ? 1.0f : 0.0f,
         .m_climb = hovers ? pedals : m_controls.m_way.y},
        wasRidden && weapon.m_uses,
        *m_roamer);

    const Junk::Runtime::FixedStepPlan plan =
        m_steps->advance(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<float>(seconds)));
    const float step = std::chrono::duration<float>(Junk::Runtime::FixedStepConfig{}.m_step).count();
    for (std::uint32_t index = 0; index < plan.m_steps; ++index) {
        m_vehicle->beforeStep(step);
        m_fall->beforeStep();
        std::ignore = m_world->step(step);
        m_vehicle->afterStep(step);
        m_course->advance();
    }
    m_course->draw(plan.m_alpha);
    m_fall->afterSteps(plan.m_alpha, seconds, *m_roamer);
    m_vehicle->show(seconds, plan.m_alpha, m_picture, *m_roamer);
    showShadows();

    const Creator::CharacterPlace now = place();
    m_surroundings.m_animator.setPlace(now);
    const bool isRidden = m_vehicle->isRidden();
    if (!isRidden) {
        m_seat->advance(seconds, *m_roamer);
    }
    if (isCarried()) {
        m_weapon->putAside(true);
    }
    if (!m_vehicle->isDriven()) {
        Roaming::FollowCamera& camera = m_camera.onFoot();
        camera.lookOver(
            !isCarried() && m_weapon->isAiming(),
            isCarried() ? std::nullopt : m_weapon->likelyTarget(*m_roamer, camera));
        camera.follow(
            now.m_position,
            isCarried() ? Vec3{} : m_roamer->velocity(),
            m_height,
            seconds,
            *m_world,
            isRidden ? VehiclePlay::withoutVehicle(*m_roamer) : m_roamer->filter());
    }
    m_camera.advance(seconds);
    m_weapon->aim(*m_roamer, m_camera.onFoot(), seconds);
    const Vec3 middle = m_vehicle->isDriven() ? m_vehicle->middle() : now.m_position;
    m_place->follow({middle.x, 0.0f, middle.z});
}

void TestGround::strike() {
    if (!isCarried()) {
        m_weapon->strike(*m_roamer);
        m_fall->watch(m_seconds);
    }
    m_guides.update(m_surroundings.m_animator, playing());
}

void TestGround::setGuides(bool areShown) {
    m_guides.show(areShown);
}

std::string TestGround::playing() const {
    if (m_fall->isPhysical()) {
        return "Physics";
    }
    if (m_vehicle->isRidden() || m_seat->isTaken()) {
        return "Posed for the seat";
    }
    const Junk::Animation::MotionFrame& frame = m_roamer->matcher().frame();
    return std::string(m_motion->nameOf(frame.m_frame)) + (frame.m_isMirrored ? ", mirrored" : "");
}

bool TestGround::isCarried() const noexcept {
    return m_vehicle->isRidden() || m_seat->isTaken() || m_fall->isFalling();
}

Creator::CharacterPlace TestGround::place() const {
    if (m_fall->isFalling()) {
        return m_fall->place();
    }
    if (m_seat->isTaken()) {
        return m_seat->sitter();
    }
    return m_vehicle->isRidden() ? m_vehicle->rider() : m_roamer->place();
}

Vec3 TestGround::pointOfInterest() const {
    const Creator::CharacterPlace here = place();
    const bool isCarriedNow = isCarried();
    std::optional<Vec3> point = isCarriedNow ? std::nullopt : m_weapon->pointOfInterest(*m_roamer);
    if (!point.has_value()) {
        point = m_vehicle->pointOfInterest();
    }
    if (!point.has_value() && !isCarriedNow) {
        const float heading = m_roamer->wantedHeading();
        point = here.m_position + Vec3{LOOKS_AHEAD * std::sin(heading), EYE_LEVEL, LOOKS_AHEAD * std::cos(heading)};
    }
    return point.has_value() ? rotate(conjugate(turnOf(here)), *point - here.m_position)
                             : Vec3{0.0f, EYE_LEVEL, LOOKS_AHEAD};
}

void TestGround::orbit(float yaw, float pitch) noexcept {
    m_camera.orbit(yaw, pitch);
}

void TestGround::zoom(float factor) noexcept {
    m_camera.zoom(factor);
}

Junk::Core::Transform TestGround::view() const {
    Junk::Core::Transform view = m_camera.transform();
    if (const std::optional<float> water = m_vehicle->waterAt(view.translation); water.has_value()) {
        view.translation.y = std::max(view.translation.y, *water + CLEAR_OF_WAVES);
    }
    return view;
}

Junk::Render::Camera TestGround::lens() const {
    return m_camera.lens();
}

const GroundPlan& TestGround::plan() const noexcept {
    return m_vehicle->plan();
}

float TestGround::distance() const {
    const Vec3 middle = place().m_position + Vec3{0.0f, 0.5f * m_height, 0.0f};
    return length(m_camera.transform().translation - middle);
}

}  // namespace MakersDozen::CharacterCreator
