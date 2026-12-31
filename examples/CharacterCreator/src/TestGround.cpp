#include "TestGround.h"

#include <algorithm>
#include <chrono>
#include <numbers>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::CharacterCreator {

namespace {

namespace Physics = Junk::Physics;
using Driving::ObstacleKind;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::uint32_t MOST_BODIES = 512;
/// How far away shadows still fall, in metres, and how large what casts them is.
constexpr float SHADOW_DISTANCE = 14.0f;
constexpr float SHADOW_SIZE = 2.0f;
/// How quickly a stick turns the camera at most, in radians a second.
constexpr float LOOKS_ASIDE = 2.6f;
constexpr float LOOKS_UP = 1.4f;
constexpr float HALF_TURN = std::numbers::pi_v<float>;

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
        {ObstacleKind::BENCH, {-4.0f, 0.0f, 3.0f}, 0.5f * HALF_TURN},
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
        !ground->m_steps.has_value()) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=device");
        return nullptr;
    }
    ground->m_course = Driving::Course::create(surroundings.m_renderer, surroundings.m_scene, *ground->m_world);
    if (ground->m_course == nullptr || !ground->m_course->setUp(testObstacles()) || !ground->setBody(body)) {
        JUNK_LOG_ERROR(TAG, "createTestGroundFailed: reason=course");
        return nullptr;
    }
    return ground;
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
    }
}

void TestGround::restart() {
    m_roamer->moveTo({});
    m_camera = {};
    static_cast<void>(m_course->setUp(testObstacles()));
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
    m_roamer->advance(seconds, m_input->wish(m_camera.heading()));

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
    m_camera.follow(feet, m_roamer->velocity(), m_height, seconds, *m_world, m_roamer->filter());
    m_place->follow({feet.x, 0.0f, feet.z});
}

Roaming::FollowCamera& TestGround::camera() noexcept {
    return m_camera;
}

float TestGround::distance() const {
    const Vec3 middle = m_roamer->standing().m_place + Vec3{0.0f, 0.5f * m_height, 0.0f};
    return length(m_camera.transform().translation - middle);
}

}  // namespace MakersDozen::CharacterCreator
