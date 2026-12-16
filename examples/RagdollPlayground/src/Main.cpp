#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Assets/AssetBytes.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Transform.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "MakersDozen/Character/RagdollComponents.h"
#include "MakersDozen/Character/RagdollDescription.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"
#include "MakersDozen/Ragdoll/AnimatedRagdoll.h"
#include "MakersDozen/Ragdoll/ReactionController.h"

namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;
using MakersDozen::Ragdoll::RagdollState;

constexpr std::string_view FRAMES_OPTION = "--frames";
constexpr float STEP_SECONDS = 1.0f / 60.0f;
constexpr std::uint64_t DEFAULT_FRAMES = 600;
constexpr std::uint64_t LIGHT_THROW_FRAME = 30;
constexpr std::uint64_t HEAVY_THROW_FRAME = 120;
constexpr float LIGHT_BALL_MASS = 1.0f;
constexpr float LIGHT_BALL_SPEED = 4.0f;
constexpr float HEAVY_BALL_MASS = 12.0f;
constexpr float HEAVY_BALL_SPEED = 9.0f;
constexpr float BALL_RADIUS = 0.1f;
constexpr float BALL_START_DISTANCE = 1.2f;
constexpr float GET_UP_SECONDS = 0.6f;
constexpr std::uint8_t PROP_LAYER = 2;
constexpr Vec3 FLOOR_HALF_EXTENTS{20.0f, 0.5f, 20.0f};
constexpr float FLOOR_FRICTION = 0.8f;
constexpr Vec3 CHEST_ABOVE_ROOT{0.0f, 0.3f, 0.0f};

template <typename... Parts>
void printLine(std::FILE* stream, const Parts&... parts) {
    std::ostringstream text;
    text << std::boolalpha << "ragdoll-playground: ";
    (text << ... << parts);
    text << '\n';
    static_cast<void>(std::fputs(text.str().c_str(), stream));
}

[[nodiscard]] std::optional<std::vector<std::byte>> readBytes(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    const std::vector<char> text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        bytes[index] = static_cast<std::byte>(text[index]);
    }
    return bytes;
}

[[nodiscard]] std::string_view stateName(RagdollState state) {
    switch (state) {
        case RagdollState::ANIMATED:
            return "animated";
        case RagdollState::REACTING:
            return "reacting";
        case RagdollState::FALLING:
            return "falling";
        case RagdollState::FALLEN:
            return "fallen";
        case RagdollState::GETTING_UP:
            return "gettingUp";
    }
    return "unknown";
}

/// A character standing on a floor in a physics world, with its ragdoll and reaction controller, and balls thrown at
/// its chest on a script: a light one it shrugs off and a heavy one that knocks it down, after which it gets up where
/// it lies. A scene animator poses the character and blends the ragdoll in from its pose stage; the animation is the
/// pack's rest pose, because the pack has no clips yet. The node entities stand in the rest pose in the rig's
/// hierarchy under a place entity, which moves to where the character gets up.
class Playground final {
public:
    [[nodiscard]] static std::unique_ptr<Playground> create(const Junk::Assets::Pack& pack) {
        std::unique_ptr<Playground> playground(new Playground);
        return playground->load(pack) ? std::move(playground) : nullptr;
    }

    void frame(std::uint64_t index) {
        if (index == LIGHT_THROW_FRAME) {
            throwBall(LIGHT_BALL_MASS, LIGHT_BALL_SPEED);
        } else if (index == HEAVY_THROW_FRAME) {
            throwBall(HEAVY_BALL_MASS, HEAVY_BALL_SPEED);
        }
        const auto start = std::chrono::steady_clock::now();
        m_joined->beforeStep(STEP_SECONDS);
        m_physics->step(STEP_SECONDS);
        m_joined->afterStep(STEP_SECONDS);
        static_cast<void>(m_animator->update(*m_scene, STEP_SECONDS));
        m_busiest = std::max(m_busiest, std::chrono::steady_clock::now() - start);
        report(index);
    }

    void finish() const {
        printLine(
            stdout,
            "finished: state=",
            stateName(m_controller->state()),
            ", busiestFrameMicroseconds=",
            std::chrono::duration_cast<std::chrono::microseconds>(m_busiest).count());
    }

private:
    Playground() = default;

    bool load(const Junk::Assets::Pack& pack) {
        m_scene = Junk::Render::SceneGraph::create(static_cast<std::uint32_t>(pack.nodes().size() + 1));
        m_registry = Junk::Components::ComponentRegistry::create(m_scene.get());
        if (m_scene == nullptr || m_registry == nullptr ||
            !MakersDozen::Character::registerRagdollComponents(*m_registry)) {
            return false;
        }
        for (std::size_t node = 0; node < pack.nodes().size(); ++node) {
            const std::optional<Junk::Render::Entity> entity = m_scene->createEntity();
            if (!entity) {
                return false;
            }
            m_nodes.push_back(*entity);
        }
        static_cast<void>(m_registry->instantiate(pack, m_nodes));
        const Junk::Animation::AnimationLibrary library = Junk::Animation::readAnimationLibrary(pack);
        if (!buildHierarchy(library)) {
            return false;
        }
        const auto description = MakersDozen::Character::readRagdoll(*m_registry, library.m_rig, m_nodes);
        if (!description) {
            printLine(stderr, "loadFailed: reason=ragdoll, detail=", description.error().m_message);
            return false;
        }
        m_physics = Junk::Physics::PhysicsWorld::create();
        if (m_physics == nullptr || !addFloor()) {
            return false;
        }
        m_ragdoll = MakersDozen::Ragdoll::ActiveRagdoll::create(
            *m_physics, description.value(), library.m_rig, library.m_restPose, Transform{});
        m_controller = m_ragdoll ? MakersDozen::Ragdoll::ReactionController::create(*m_ragdoll) : nullptr;
        if (m_controller == nullptr) {
            printLine(stderr, "loadFailed: reason=physics");
            return false;
        }
        m_animator = Junk::SceneAnimation::SceneAnimator::create(library, m_nodes);
        m_joined = m_animator ? MakersDozen::Ragdoll::AnimatedRagdoll::create(*m_animator, *m_controller) : nullptr;
        if (m_joined == nullptr || !m_animator->update(*m_scene, 0.0f)) {
            printLine(stderr, "loadFailed: reason=animation");
            return false;
        }
        printLine(stdout, "loaded: bodies=", m_ragdoll->partCount(), ", massKilograms=", m_ragdoll->mass());
        return true;
    }

    bool buildHierarchy(const Junk::Animation::AnimationLibrary& library) {
        const std::optional<Junk::Render::Entity> place = m_scene->createEntity();
        if (!place || library.m_rig.m_parents.size() != m_nodes.size()) {
            return false;
        }
        m_place = *place;
        for (std::size_t node = 0; node < m_nodes.size(); ++node) {
            const std::uint32_t parent = library.m_rig.m_parents[node];
            const Junk::Render::Entity holder = parent == Junk::Assets::NO_INDEX ? m_place : m_nodes[parent];
            if (!m_scene->setParent(m_nodes[node], holder) ||
                !m_scene->setLocalTransform(m_nodes[node], library.m_restPose[node])) {
                return false;
            }
        }
        return true;
    }

    bool addFloor() {
        auto shape = Junk::Physics::Shape::box(FLOOR_HALF_EXTENTS);
        if (!shape) {
            return false;
        }
        Junk::Physics::BodyDesc floor;
        floor.m_shape = shape.value();
        floor.m_motion = Junk::Physics::MotionType::STATIC;
        floor.m_position = Vec3{0.0f, -FLOOR_HALF_EXTENTS.y, 0.0f};
        floor.m_friction = FLOOR_FRICTION;
        return m_physics->createBody(floor).has_value();
    }

    void throwBall(float mass, float speed) {
        auto shape = Junk::Physics::Shape::sphere(BALL_RADIUS);
        if (!shape) {
            return;
        }
        const Vec3 chest = m_ragdoll->partTransform(0).translation + CHEST_ABOVE_ROOT;
        Junk::Physics::BodyDesc ball;
        ball.m_shape = shape.value();
        ball.m_position = chest + Vec3{0.0f, 0.0f, BALL_START_DISTANCE};
        ball.m_linearVelocity = Vec3{0.0f, 0.0f, -speed};
        ball.m_gravityFactor = 0.0f;
        ball.m_mass = mass;
        ball.m_layer = PROP_LAYER;
        ball.m_continuous = true;
        if (m_physics->createBody(ball)) {
            printLine(stdout, "thrown: massKilograms=", mass, ", metresPerSecond=", speed);
        }
    }

    void report(std::uint64_t index) {
        const RagdollState state = m_controller->state();
        if (state == m_lastState) {
            return;
        }
        m_lastState = state;
        printLine(
            stdout,
            "state: frame=",
            index,
            ", state=",
            stateName(state),
            ", rootHeight=",
            m_ragdoll->partTransform(0).translation.y);
        if (state != RagdollState::FALLEN) {
            return;
        }
        const std::optional<Transform> place = m_controller->restingPlace();
        printLine(stdout, "fallen: faceUp=", m_controller->faceUp());
        if (place && m_scene->setLocalTransform(m_place, *place)) {
            m_controller->getUp(GET_UP_SECONDS);
        }
    }

    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    std::vector<Junk::Render::Entity> m_nodes;
    Junk::Render::Entity m_place{};
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_physics;
    std::unique_ptr<MakersDozen::Ragdoll::ActiveRagdoll> m_ragdoll;
    std::unique_ptr<MakersDozen::Ragdoll::ReactionController> m_controller;
    std::unique_ptr<Junk::SceneAnimation::SceneAnimator> m_animator;
    std::unique_ptr<MakersDozen::Ragdoll::AnimatedRagdoll> m_joined;
    RagdollState m_lastState = RagdollState::ANIMATED;
    std::chrono::steady_clock::duration m_busiest{};
};

[[nodiscard]] std::optional<std::uint64_t> parseFrames(int argc, char** argv) {
    if (argc == 2) {
        return DEFAULT_FRAMES;
    }
    if (argc != 4 || std::string_view(argv[2]) != FRAMES_OPTION) {
        return std::nullopt;
    }
    const std::string_view value(argv[3]);
    std::uint64_t frames = 0;
    const std::from_chars_result result = std::from_chars(value.data(), value.data() + value.size(), frames);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size() || frames == 0) {
        return std::nullopt;
    }
    return frames;
}

}  // namespace

int main(int argc, char** argv) {
    const std::optional<std::uint64_t> frames = argc >= 2 ? parseFrames(argc, argv) : std::nullopt;
    if (!frames) {
        printLine(stderr, "usage: ragdoll-playground <character.junk> [--frames <positive count>]");
        return 2;
    }
    std::optional<std::vector<std::byte>> bytes = readBytes(argv[1]);
    if (!bytes) {
        printLine(stderr, "loadFailed: reason=read, path=", std::string_view(argv[1]));
        return 1;
    }
    Junk::Assets::PackReadResult pack =
        Junk::Assets::Pack::read(Junk::Assets::OwnedAssetBytes::create(std::move(*bytes)));
    if (!pack) {
        printLine(stderr, "loadFailed: reason=pack, detail=", Junk::Assets::describe(pack.error()));
        return 1;
    }
    const std::unique_ptr<Playground> playground = Playground::create(pack.value());
    if (playground == nullptr) {
        return 1;
    }
    for (std::uint64_t index = 0; index < *frames; ++index) {
        playground->frame(index);
    }
    playground->finish();
    return 0;
}
