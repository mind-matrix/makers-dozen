#include "CreatorCharacter.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Mat4.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Camera.h"
#include "Junk/Render/Light.h"
#include "Junk/Render/MeshRenderer.h"
#include "Junk/Render/PackScene.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "Junk/SpringChains/PackSpringChains.h"
#include "Junk/SpringChains/SpringChains.h"
#include "Junk/Wind/WindField.h"
#include "MakersDozen/Character/CharacterShape.h"
#include "MakersDozen/Character/RagdollComponents.h"
#include "MakersDozen/Character/ShapeComponents.h"

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::string_view TAG = "CharacterCreator";

struct StudioLight {
    float m_yawRadians = 0.0f;
    float m_pitchRadians = 0.0f;
    Junk::Core::Vec3 m_colour{};
    float m_lux = 0.0f;
    bool m_castsShadows = false;
};

constexpr std::array<StudioLight, 3> STUDIO_LIGHTS{{
    {.m_yawRadians = 0.55f,
     .m_pitchRadians = -0.55f,
     .m_colour = {1.0f, 0.95f, 0.88f},
     .m_lux = 2.6f,
     .m_castsShadows = true},
    {.m_yawRadians = -0.9f, .m_pitchRadians = -0.15f, .m_colour = {0.82f, 0.88f, 1.0f}, .m_lux = 0.7f},
    {.m_yawRadians = std::numbers::pi_v<float> - 0.7f,
     .m_pitchRadians = -0.45f,
     .m_colour = {0.9f, 0.94f, 1.0f},
     .m_lux = 2.2f},
}};
constexpr std::uint32_t EXTRA_ENTITIES = 1 + STUDIO_LIGHTS.size();
constexpr Junk::Core::Vec3 BREEZE_VELOCITY{0.4f, 0.0f, -1.2f};
constexpr float BREEZE_GUST_STRENGTH = 0.6f;
constexpr float BREEZE_GUST_PERIOD_SECONDS = 2.5f;
constexpr float BREEZE_TURBULENCE_STRENGTH = 0.5f;
constexpr float BREEZE_TURBULENCE_SCALE_METRES = 0.6f;
constexpr std::uint32_t BREEZE_SEED = 7;
constexpr std::int32_t SPRING_STAGE_ORDER = 1;

namespace Render = Junk::Render;

std::optional<Render::Entity> findMorphEntity(Render::SceneGraph& scene, std::span<const Render::Entity> nodes) {
    for (const Render::Entity node : nodes) {
        if (!scene.morphWeights(node).empty() && scene.component<Render::MeshRenderer>(node) != nullptr) {
            return node;
        }
    }
    return std::nullopt;
}

bool addStudioLights(Render::SceneGraph& scene, Render::Entity camera) {
    for (const StudioLight& studio : STUDIO_LIGHTS) {
        const std::optional<Render::Entity> light = scene.createEntity(
            Junk::Core::Transform{
                .rotation = Junk::Core::Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, studio.m_yawRadians) *
                            Junk::Core::Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, studio.m_pitchRadians)},
            camera);
        if (!light.has_value() || !scene.setComponent(
                                      *light,
                                      Render::Light{
                                          .type = Render::LightType::DIRECTIONAL,
                                          .color = studio.m_colour,
                                          .intensity = studio.m_lux,
                                          .castsShadows = studio.m_castsShadows})) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::unique_ptr<CreatorCharacter> CreatorCharacter::create(
    Render::ForwardRenderer& renderer,
    const Render::MaterialShaderLibrary& library,
    const Junk::Assets::Pack& pack) {
    std::unique_ptr<CreatorCharacter> character(new CreatorCharacter());
    character->m_pack =
        Render::PackScene::create(renderer, library, pack, {}, Render::PackSceneOptions{.m_reflectEnvironment = true});
    character->m_scene = Render::SceneGraph::create(static_cast<std::uint32_t>(pack.nodes().size()) + EXTRA_ENTITIES);
    if (character->m_pack == nullptr || character->m_scene == nullptr) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=pack");
        return nullptr;
    }
    Render::SceneGraph& scene = *character->m_scene;
    const std::optional<Render::PackSceneInstance> instance = character->m_pack->instantiate(scene);
    const std::optional<Render::Entity> camera = scene.createEntity();
    if (!instance.has_value() || !camera.has_value() || !scene.setComponent(*camera, Render::Camera{}) ||
        !addStudioLights(scene, *camera)) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=scene");
        return nullptr;
    }
    character->m_camera = *camera;

    character->m_registry = Junk::Components::ComponentRegistry::create(&scene);
    if (character->m_registry == nullptr || !Character::registerShapeComponents(*character->m_registry) ||
        !Character::registerRagdollComponents(*character->m_registry)) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=components");
        return nullptr;
    }
    static_cast<void>(character->m_registry->instantiate(pack, instance->m_nodes));
    const Character::CreatorKitComponent* kit = Character::findCreatorKit(*character->m_registry, instance->m_nodes);
    const std::optional<Render::Entity> morphEntity = findMorphEntity(scene, instance->m_nodes);
    if (kit == nullptr || !morphEntity.has_value()) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=notACreatorCharacter");
        return nullptr;
    }
    character->m_kit = *kit;
    character->m_body = *morphEntity;
    if (!character->wear(Character::creatorPickOf(*kit))) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=look");
        return nullptr;
    }
    const Render::MeshHandle mesh = scene.component<Render::MeshRenderer>(*morphEntity)->mesh;
    const Render::PackScene& packScene = *character->m_pack;
    auto shape = Character::CharacterShape::create(
        *character->m_registry, scene, instance->m_nodes, *morphEntity, [&packScene, mesh](std::string_view name) {
            return packScene.findMorphTarget(mesh, name);
        });
    if (!shape) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=shape, message=", std::string_view(shape.error().m_message));
        return nullptr;
    }
    character->m_shape = std::move(shape).value();

    Junk::Animation::AnimationLibrary animations = Junk::Animation::readAnimationLibrary(pack);
    for (const auto& clip : animations.m_clips) {
        character->m_clips.push_back(clip.m_name);
    }
    character->m_animator = Junk::SceneAnimation::SceneAnimator::create(std::move(animations), instance->m_nodes);
    character->m_nodes = instance->m_nodes;
    if (character->m_animator == nullptr || !character->m_shape->attach(*character->m_animator)) {
        JUNK_LOG_ERROR(TAG, "characterFailed: reason=animator");
        return nullptr;
    }
    Junk::SpringChains::SpringChainSetup springs = Junk::SpringChains::springChainsOf(pack);
    const std::size_t chains = springs.m_chains.size();
    if (chains > 0) {
        character->m_wind = Junk::Wind::WindField::create(Junk::Wind::WindSettings{
            .m_velocity = BREEZE_VELOCITY,
            .m_gusts = {.m_strength = BREEZE_GUST_STRENGTH, .m_period = BREEZE_GUST_PERIOD_SECONDS},
            .m_turbulence = {.m_strength = BREEZE_TURBULENCE_STRENGTH, .m_scale = BREEZE_TURBULENCE_SCALE_METRES},
            .m_seed = BREEZE_SEED});
        character->m_springs = Junk::SpringChains::SpringChainStage::create(
            *character->m_animator,
            std::move(springs),
            Junk::SpringChains::SpringChainConfig{.m_order = SPRING_STAGE_ORDER});
        if (character->m_wind == nullptr || character->m_springs == nullptr) {
            JUNK_LOG_ERROR(TAG, "characterFailed: reason=springChains");
            return nullptr;
        }
        character->m_springs->setWind(character->m_wind.get());
    }
    JUNK_LOG_INFO(
        TAG,
        "characterPlaced: character=",
        std::string_view(character->m_kit.m_character),
        ", nodes=",
        pack.nodes().size(),
        ", parameters=",
        character->m_shape->parameters().size(),
        ", clips=",
        character->m_clips.size(),
        ", springChains=",
        chains);
    return character;
}

CreatorCharacter::~CreatorCharacter() = default;

Render::SceneGraph& CreatorCharacter::scene() noexcept {
    return *m_scene;
}

Render::Entity CreatorCharacter::camera() const noexcept {
    return m_camera;
}

Character::CharacterShape& CreatorCharacter::shape() noexcept {
    return *m_shape;
}

const Character::CreatorKitComponent& CreatorCharacter::kit() const noexcept {
    return m_kit;
}

std::span<const std::string> CreatorCharacter::clips() const noexcept {
    return m_clips;
}

Junk::Core::Aabb CreatorCharacter::posedBounds() const {
    Junk::Core::Aabb box{};
    for (const Render::Entity node : m_nodes) {
        if (const std::optional<Junk::Core::Mat4> world = m_scene->worldMatrix(node); world.has_value()) {
            box = Junk::Core::merge(box, Junk::Core::transformPoint(*world, Junk::Core::Vec3{}));
        }
    }
    if (Junk::Core::isEmpty(box)) {
        return box;
    }
    const Junk::Core::Vec3 padding{POSE_PADDING, POSE_PADDING, POSE_PADDING};
    return Junk::Core::Aabb{.min = box.min - padding, .max = box.max + padding};
}

bool CreatorCharacter::wear(const Character::CreatorPick& pick) {
    if (pick.m_skinTint >= std::max<std::size_t>(m_kit.m_skinTints.size(), 1) ||
        pick.m_hairStyle >= std::max<std::size_t>(m_kit.m_hairStyles.size(), 1)) {
        return false;
    }
    const Render::MeshRenderer* shown = m_scene->component<Render::MeshRenderer>(m_body);
    if (shown == nullptr) {
        return false;
    }
    Render::MeshRenderer look = *shown;
    if (!m_kit.m_skinTints.empty()) {
        const std::optional<std::uint32_t> variant = m_pack->findMaterialVariant(m_kit.m_skinTints[pick.m_skinTint]);
        if (!variant.has_value()) {
            return false;
        }
        look.partMaterials = m_pack->variantMaterials(look.mesh, *variant);
    }
    look.hiddenParts = Character::creatorHiddenParts(m_kit, pick.m_hairStyle);
    return m_scene->setComponent(m_body, look);
}

bool CreatorCharacter::play(std::string_view name, float fadeSeconds) {
    const std::optional<std::uint32_t> clip = m_animator->animator().findClip(name);
    if (!clip.has_value()) {
        return false;
    }
    if (!m_animator->animator().currentClip().has_value() || !(fadeSeconds > 0.0f)) {
        return m_animator->animator().play(*clip);
    }
    return m_animator->animator().crossFade(*clip, fadeSeconds);
}

void CreatorCharacter::update(float seconds) {
    if (m_wind != nullptr) {
        m_wind->advance(seconds);
    }
    if (m_animator != nullptr && !m_animator->update(*m_scene, seconds)) {
        JUNK_LOG_WARN(TAG, "animationStopped");
        m_springs.reset();
        m_animator.reset();
    }
    m_scene->updateWorldMatrices();
}

}  // namespace MakersDozen::CharacterCreator
