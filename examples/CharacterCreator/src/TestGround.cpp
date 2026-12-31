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
using Driving::ObstacleKind;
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
/// Where the weapon lies.
constexpr Driving::Obstacle TABLE{ObstacleKind::TABLE, {-2.3f, 0.0f, 4.0f}, 0.0f};
/// From where on a control counts as pressed.
constexpr float PRESSED = 0.5f;

}  // namespace

std::vector<Driving::Obstacle> testObstacles() {
    std::vector<Driving::Obstacle> obstacles{
        {ObstacleKind::HURDLE, {0.0f, 0.0f, 7.0f}},
        {ObstacleKind::HURDLE, {0.0f, 0.0f, 12.0f}},
        {ObstacleKind::LOW_WALL, {0.0f, 0.0f, 18.0f}},
        {ObstacleKind::PLATFORM, {0.0f, 0.0f, 25.0f}},
        {ObstacleKind::LEDGE, {0.0f, 0.0f, 30.5f}},
        {ObstacleKind::STAIRS, {0.0f, 0.0f, 33.4f}, HALF_TURN},
        {ObstacleKind::STAIRS, {-7.0f, 0.0f, 12.0f}},
        {ObstacleKind::LEDGE, {-7.0f, 0.0f, 14.9f}},
        {ObstacleKind::PLATFORM, {-7.0f, 0.0f, 19.0f}},
        {ObstacleKind::LOW_WALL, {-7.0f, 0.0f, 24.0f}, 0.25f},
        {ObstacleKind::RAMP, {7.0f, 0.0f, 22.0f}},
        {ObstacleKind::BENCH, {4.0f, 0.0f, 3.0f}, -0.5f * HALF_TURN},
        {ObstacleKind::BENCH, {-5.4f, 0.0f, 3.0f}, 0.5f * HALF_TURN},
        TABLE,
        {ObstacleKind::TARGET, {-3.3f, 0.0f, 11.5f}, HALF_TURN},
        {ObstacleKind::TARGET, {3.2f, 0.0f, 14.5f}, HALF_TURN + 0.3f},
        {ObstacleKind::TARGET, {-3.7f, 0.0f, 19.0f}, HALF_TURN},
        {ObstacleKind::TARGET, {3.4f, 0.0f, 22.5f}, HALF_TURN + 0.2f},
        {ObstacleKind::TARGET, {-3.4f, 0.0f, 28.0f}, HALF_TURN},
        {ObstacleKind::BARREL, {6.2f, 0.0f, 15.0f}},
        {ObstacleKind::BARREL, {7.1f, 0.0f, 15.3f}},
        {ObstacleKind::CRATE, {5.6f, 0.0f, 11.0f}, 0.2f},
        {ObstacleKind::CRATE, {6.7f, 0.0f, 11.1f}, -0.1f},
        {ObstacleKind::CRATE, {6.1f, 0.9f, 11.05f}, 0.4f}};
    for (int index = 0; index < 5; ++index) {
        const float side = index % 2 == 0 ? 0.5f : -0.5f;
        obstacles.push_back({ObstacleKind::CONE, {6.5f + side, 0.0f, 1.0f + 1.6f * static_cast<float>(index)}});
    }
    return obstacles;
}

TestGround::TestGround(const Surroundings& surroundings, std::shared_ptr<const Roaming::RoamingMotion> motion) :
        m_surroundings(surroundings),
        m_motion(std::move(motion)),
        m_settings{.m_shadowDistance = SHADOW_DISTANCE, .m_size = SHADOW_SIZE},
        m_steps(Junk::Runtime::FixedStepAccumulator::create({})) {
}

TestGround::~TestGround() {
    m_weapon.reset();
    m_surroundings.m_animator.stopSteering();
    m_surroundings.m_animator.setPlace({});
}

std::unique_ptr<TestGround> TestGround::create(
    const Surroundings& surroundings,
    std::shared_ptr<const Roaming::RoamingMotion> motion,
    const Creator::BodyShape& body) {
    std::unique_ptr<TestGround> ground(new TestGround(surroundings, std::move(motion)));
    ground->m_place = Vehicles::Showroom::create(
        surroundings.m_renderer, surroundings.m_scene, Vehicles::Setting::DAY, ground->m_settings);
    ground->m_world = Physics::PhysicsWorld::create({.m_maxBodies = MOST_BODIES});
    ground->m_input = Roaming::RoamerInput::create();
    if (ground->m_place == nullptr || ground->m_world == nullptr || ground->m_input == nullptr ||
        !ground->m_steps.has_value() || !ground->bindWeapon()) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=device");
        return nullptr;
    }
    ground->m_course = Driving::Course::create(surroundings.m_renderer, surroundings.m_scene, *ground->m_world);
    if (ground->m_course == nullptr || !ground->m_course->setUp(testObstacles()) || !ground->setBody(body)) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=course");
        return nullptr;
    }
    std::vector<Driving::Obstacle> targets = testObstacles();
    std::erase_if(targets, [](const Driving::Obstacle& obstacle) { return obstacle.m_kind != ObstacleKind::TARGET; });
    ground->m_weapon = std::make_unique<WeaponPlay>(
        WeaponPlay::Surroundings{
            surroundings.m_port,
            surroundings.m_items,
            surroundings.m_animator,
            surroundings.m_model,
            *ground->m_world,
            *ground->m_course},
        TABLE,
        std::move(targets));
    return ground;
}

bool TestGround::bindWeapon() {
    Junk::Input::ActionMap& actions = m_input->actions();
    for (const auto& [action, name] :
         {std::pair{&m_actions.m_use, "use"},
          std::pair{&m_actions.m_stow, "stow"},
          std::pair{&m_actions.m_aim, "aim"},
          std::pair{&m_actions.m_strike, "strike"},
          std::pair{&m_actions.m_strikeAiming, "strikeAiming"}}) {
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
           actions.bind(m_actions.m_strikeAiming, Junk::Input::MouseButtonBinding{MouseButton::LEFT});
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

bool TestGround::setBody(const Creator::BodyShape& body) {
    Creator::Animator& animator = m_surroundings.m_animator;
    const Junk::Animation::Standing standing = m_roamer == nullptr ? Junk::Animation::Standing{} : m_roamer->standing();
    animator.stopSteering();
    m_roamer.reset();
    m_height = body.m_height;
    m_roamer = Roaming::Roamer::create(
        m_motion, *m_world, {.m_legLength = animator.legLength(), .m_height = body.m_height}, standing);
    if (m_roamer == nullptr) {
        return false;
    }
    animator.steer(*m_roamer, m_roamer->floor());
    return true;
}

void TestGround::setShadowTexels(std::uint32_t texels) {
    if (std::exchange(m_settings.m_shadowTexels, texels) != texels) {
        m_place->setSettings(m_settings);
    }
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
    }
}

void TestGround::restart() {
    m_roamer->moveTo({});
    m_camera = {};
    static_cast<void>(m_course->setUp(testObstacles()));
    m_weapon->layOut();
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
    m_roamer->advance(
        seconds, m_weapon->steer(m_input->wish(m_camera.heading()), weaponWish(), *m_roamer, m_camera, seconds));

    const Junk::Runtime::FixedStepPlan plan =
        m_steps->advance(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::duration<float>(seconds)));
    const float step = std::chrono::duration<float>(Junk::Runtime::FixedStepConfig{}.m_step).count();
    for (std::uint32_t index = 0; index < plan.m_steps; ++index) {
        std::ignore = m_world->step(step);
        m_course->advance();
    }
    m_course->draw(plan.m_alpha);

    m_surroundings.m_animator.setPlace(m_roamer->place());
    const Vec3& feet = m_roamer->standing().m_place;
    m_camera.lookOver(m_weapon->isAiming(), m_weapon->likelyTarget(*m_roamer, m_camera));
    m_camera.follow(feet, m_roamer->velocity(), m_height, seconds, *m_world, m_roamer->filter());
    m_weapon->aim(*m_roamer, m_camera, seconds);
    m_place->follow({feet.x, 0.0f, feet.z});
}

void TestGround::strike() {
    m_weapon->strike(*m_roamer);
}

Roaming::FollowCamera& TestGround::camera() noexcept {
    return m_camera;
}

float TestGround::distance() const {
    const Vec3 middle = m_roamer->standing().m_place + Vec3{0.0f, 0.5f * m_height, 0.0f};
    return length(m_camera.transform().translation - middle);
}

}  // namespace MakersDozen::CharacterCreator
