#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Result.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"

namespace MakersDozen::Character {

/// Why a character's shape components do not describe a body shape.
enum class ShapeErrorCode : std::uint8_t {
    /// No node carries a `CharacterShapeComponent`.
    NO_SHAPE,
    /// More than one node carries one, its lists differ in length, a parameter repeats, or a value is outside [0, 1].
    BAD_SHAPE,
    /// A target the shape names is not a morph target of the mesh, or the mesh's entity has no weight for it.
    MISSING_TARGET,
    /// A `BoneShapeComponent`'s lists differ in length, or it names a target the shape does not, or an offset is not
    /// finite.
    BAD_BONE_SHAPE,
};

/// A refusal, with a sentence naming the parameter, target or bone at fault.
struct ShapeError {
    ShapeErrorCode m_code = ShapeErrorCode::NO_SHAPE;
    std::string m_message{};
};

/// The index of the morph target named `name` in the weights of the character's mesh entity (see
/// `Junk::Render::PackScene::findMorphTarget`), or `std::nullopt` when the mesh has no such target.
using MorphTargetLookup = std::function<std::optional<std::uint32_t>(std::string_view name)>;

/// A character's body shape sliders at run time, read from the shape components md wrote on it.
///
/// Each parameter has a value within [0, 1], starting at the one it was built at (its base value). Above the base
/// value the body moves towards the parameter's raise target, at weight (value - base) / (1 - base); below it, towards
/// the lower target, at weight (base - value) / base. Setting a value writes those weights into the mesh entity's
/// `Junk::Render::MorphWeights` at once, and the bones' rest positions follow through the pose: `applyToPose` adds
/// each bone's offsets, weighted the same way, to its local translation. `attach` makes a `SceneAnimator` do that on
/// every pose, so the skeleton and the skin keep fitting the reshaped body while clips play.
class CharacterShape final {
public:
    /// Reads the shape components `registry` holds on `nodeEntities`, one entity per rig node in node order (as
    /// `Junk::Render::PackSceneInstance::m_nodes` gives them), for the mesh drawn by `meshEntity` in `scene`, whose
    /// targets `lookup` finds. Every value starts at its base value. Fails when the components do not describe a shape
    /// this mesh can take.
    [[nodiscard]] static Junk::Core::Result<std::unique_ptr<CharacterShape>, ShapeError> create(
        Junk::Components::ComponentRegistry& registry,
        Junk::Render::SceneGraph& scene,
        std::span<const Junk::Render::Entity> nodeEntities,
        Junk::Render::Entity meshEntity,
        const MorphTargetLookup& lookup);

    ~CharacterShape();
    CharacterShape(const CharacterShape&) = delete;
    CharacterShape& operator=(const CharacterShape&) = delete;

    /// The parameters' names, in the order the character lists them.
    [[nodiscard]] std::span<const std::string> parameters() const noexcept;

    /// The index of the parameter named `name`, or `std::nullopt` when the character has none.
    [[nodiscard]] std::optional<std::size_t> findParameter(std::string_view name) const;

    /// The value of parameter `parameter`, or 0 for an index that is not a parameter's.
    [[nodiscard]] float value(std::size_t parameter) const noexcept;

    /// The value parameter `parameter` was built at, or 0 for an index that is not a parameter's.
    [[nodiscard]] float baseValue(std::size_t parameter) const noexcept;

    /// Sets parameter `parameter` to `value`, clamped to [0, 1], and writes its targets' weights. Returns `false`,
    /// changing nothing, when `parameter` is not a parameter's index or `value` is not finite.
    bool setValue(std::size_t parameter, float value);

    /// Sets every parameter back to its base value.
    void reset();

    /// The rig nodes whose local translation `applyToPose` changes, in ascending order.
    [[nodiscard]] std::span<const std::uint32_t> drivenNodes() const noexcept;

    /// Adds to the local translation of each driven node of `pose`, one local transform per rig node, its offsets
    /// weighted by the current values. Nodes beyond the end of `pose` are left out.
    void applyToPose(std::span<Junk::Core::Transform> pose) const;

    /// Makes `animator`, posing this character's entities, apply the shape on every pose (its pose stage, replacing
    /// any other; see `Junk::SceneAnimation::SceneAnimator::setPoseStage`). The shape must outlive the stage: detach
    /// it with an empty stage before destroying the shape. Returns `false` when the animator refuses the stage.
    bool attach(Junk::SceneAnimation::SceneAnimator& animator) const;

private:
    struct BoneOffset {
        std::size_t m_target = 0;
        Junk::Core::Vec3 m_offset{};
    };
    struct DrivenBone {
        std::uint32_t m_node = 0;
        std::vector<BoneOffset> m_offsets{};
    };

    CharacterShape(Junk::Render::SceneGraph& scene, Junk::Render::Entity meshEntity);

    void writeWeights(std::size_t parameter);

    Junk::Render::SceneGraph& m_scene;
    Junk::Render::Entity m_meshEntity{};
    std::vector<std::string> m_parameters{};
    std::vector<float> m_baseValues{};
    std::vector<float> m_values{};
    std::vector<std::optional<std::uint32_t>> m_targetIndices{};
    std::vector<float> m_targetWeights{};
    std::vector<DrivenBone> m_bones{};
    std::vector<std::uint32_t> m_drivenNodes{};
};

}  // namespace MakersDozen::Character
