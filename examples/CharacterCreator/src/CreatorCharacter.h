#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Assets/Pack.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Aabb.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/PackScene.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "Junk/SpringChains/SpringChains.h"
#include "Junk/Wind/WindField.h"
#include "MakersDozen/Character/CharacterShape.h"
#include "MakersDozen/Character/ShapeComponents.h"

namespace MakersDozen::CharacterCreator {

/// One cooked creator character on screen: its pack placed in a scene graph of its own with a camera and a studio rig
/// of warm key, cool fill and rim lights that turn with the camera, the key casting shadows, its body shape sliders
/// (`Character::CharacterShape`) applied on every pose of its clips, its spring chains (swaying hair) blown by a gentle
/// breeze, and its creator kit.
class CreatorCharacter final {
public:
    /// How far the skin reaches past the outermost joints, in metres: the top of the head past the head joint and the
    /// fingertips past the hand joints.
    static constexpr float POSE_PADDING = 0.18f;

    /// Places `pack`, a pack md built from a character spec with a creator section, for `renderer` with the shaders of
    /// `library`. Returns `nullptr`, after logging the reason, when the pack cannot be drawn or does not carry a body
    /// shape and a creator kit.
    [[nodiscard]] static std::unique_ptr<CreatorCharacter> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        const Junk::Assets::Pack& pack);

    ~CreatorCharacter();
    CreatorCharacter(const CreatorCharacter&) = delete;
    CreatorCharacter& operator=(const CreatorCharacter&) = delete;

    [[nodiscard]] Junk::Render::SceneGraph& scene() noexcept;
    [[nodiscard]] Junk::Render::Entity camera() const noexcept;
    [[nodiscard]] Character::CharacterShape& shape() noexcept;
    [[nodiscard]] const Character::CreatorKitComponent& kit() const noexcept;

    /// The names of the character's clips, in pack order.
    [[nodiscard]] std::span<const std::string> clips() const noexcept;

    /// The box around the character's joints as last posed by `update`, grown by `POSE_PADDING` on every side to cover
    /// the skin around them, for framing it.
    [[nodiscard]] Junk::Core::Aabb posedBounds() const;

    /// Shows the skin tint and the hair style of `pick`, which the character switches between in place; its outfit is
    /// the one the character wears. Returns `false`, changing nothing, when the kit offers no such skin tint or hair
    /// style or the pack has no material variant for the skin tint.
    bool wear(const Character::CreatorPick& pick);
    /// Plays the clip named `name` from its start, fading over `fadeSeconds` from the one playing. Returns `false`
    /// when the character has no such clip.
    bool play(std::string_view name, float fadeSeconds);

    /// Advances the clip and the breeze by `seconds` and poses the character with its body shape and its spring chains,
    /// then updates the world matrices.
    void update(float seconds);

private:
    CreatorCharacter() = default;

    std::unique_ptr<Junk::Render::PackScene> m_pack;
    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    std::unique_ptr<Character::CharacterShape> m_shape;
    std::unique_ptr<Junk::Wind::WindField> m_wind;
    std::unique_ptr<Junk::SceneAnimation::SceneAnimator> m_animator;
    std::unique_ptr<Junk::SpringChains::SpringChainStage> m_springs;
    Character::CreatorKitComponent m_kit{};
    std::vector<std::string> m_clips{};
    std::vector<Junk::Render::Entity> m_nodes{};
    Junk::Render::Entity m_camera{};
    Junk::Render::Entity m_body{};
};

}  // namespace MakersDozen::CharacterCreator
