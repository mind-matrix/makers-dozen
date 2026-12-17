#include "MakersDozen/Character/CharacterShape.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "MakersDozen/Character/ShapeComponents.h"

namespace MakersDozen::Character {

namespace {

using Result = Junk::Core::Result<std::unique_ptr<CharacterShape>, ShapeError>;

constexpr std::size_t TARGETS_PER_PARAMETER = 2;
constexpr std::size_t RAISE = 0;
constexpr std::size_t LOWER = 1;

[[nodiscard]] Result fail(ShapeErrorCode code, std::string message) {
    return Result::failure(ShapeError{.m_code = code, .m_message = std::move(message)});
}

[[nodiscard]] bool isFinite(const Junk::Core::Vec3& vector) {
    return std::isfinite(vector.x) && std::isfinite(vector.y) && std::isfinite(vector.z);
}

[[nodiscard]] std::optional<std::string> checkShape(const CharacterShapeComponent& shape) {
    const std::size_t count = shape.m_parameters.size();
    if (shape.m_values.size() != count || shape.m_raiseTargets.size() != count ||
        shape.m_lowerTargets.size() != count) {
        return "the shape's parameters, values, raiseTargets and lowerTargets differ in length";
    }
    for (std::size_t parameter = 0; parameter < count; ++parameter) {
        const std::string& name = shape.m_parameters[parameter];
        if (std::count(shape.m_parameters.begin(), shape.m_parameters.end(), name) > 1) {
            return "parameter " + name + " appears more than once";
        }
        const float value = shape.m_values[parameter];
        if (!(value >= 0.0f && value <= 1.0f)) {
            return "parameter " + name + " has a value outside [0, 1]";
        }
    }
    return std::nullopt;
}

}  // namespace

CharacterShape::CharacterShape(Junk::Render::SceneGraph& scene, Junk::Render::Entity meshEntity) :
        m_scene(scene), m_meshEntity(meshEntity) {
}

CharacterShape::~CharacterShape() = default;

Result CharacterShape::create(
    Junk::Components::ComponentRegistry& registry,
    Junk::Render::SceneGraph& scene,
    std::span<const Junk::Render::Entity> nodeEntities,
    Junk::Render::Entity meshEntity,
    const MorphTargetLookup& lookup) {
    const CharacterShapeComponent* shape = nullptr;
    for (const Junk::Render::Entity entity : nodeEntities) {
        const CharacterShapeComponent* found = registry.get<CharacterShapeComponent>(entity);
        if (found == nullptr) {
            continue;
        }
        if (shape != nullptr) {
            return fail(ShapeErrorCode::BAD_SHAPE, "more than one node carries a character shape");
        }
        shape = found;
    }
    if (shape == nullptr) {
        return fail(ShapeErrorCode::NO_SHAPE, "no node carries a character shape");
    }
    if (std::optional<std::string> problem = checkShape(*shape)) {
        return fail(ShapeErrorCode::BAD_SHAPE, std::move(*problem));
    }

    std::unique_ptr<CharacterShape> result(new CharacterShape(scene, meshEntity));
    const std::size_t weights = scene.morphWeights(meshEntity).size();
    std::vector<std::string> targetNames;
    for (std::size_t parameter = 0; parameter < shape->m_parameters.size(); ++parameter) {
        for (const std::string& target : {shape->m_raiseTargets[parameter], shape->m_lowerTargets[parameter]}) {
            targetNames.push_back(target);
            if (target.empty()) {
                result->m_targetIndices.emplace_back();
                continue;
            }
            const std::optional<std::uint32_t> index = lookup(target);
            if (!index || *index >= weights) {
                return fail(ShapeErrorCode::MISSING_TARGET, "the mesh has no weight for morph target " + target);
            }
            result->m_targetIndices.push_back(index);
        }
    }
    result->m_parameters = shape->m_parameters;
    result->m_baseValues = shape->m_values;
    result->m_values = shape->m_values;
    result->m_targetWeights.assign(result->m_targetIndices.size(), 0.0f);

    for (std::size_t node = 0; node < nodeEntities.size(); ++node) {
        const BoneShapeComponent* bone = registry.get<BoneShapeComponent>(nodeEntities[node]);
        if (bone == nullptr) {
            continue;
        }
        const std::string nodeName = "the bone shape of node " + std::to_string(node);
        if (bone->m_targets.size() != bone->m_offsets.size()) {
            return fail(ShapeErrorCode::BAD_BONE_SHAPE, nodeName + " does not have as many targets as offsets");
        }
        DrivenBone driven{.m_node = static_cast<std::uint32_t>(node)};
        for (std::size_t entry = 0; entry < bone->m_targets.size(); ++entry) {
            const auto target = std::find(targetNames.begin(), targetNames.end(), bone->m_targets[entry]);
            if (bone->m_targets[entry].empty() || target == targetNames.end()) {
                return fail(
                    ShapeErrorCode::BAD_BONE_SHAPE,
                    nodeName + " names target " + bone->m_targets[entry] + ", which the shape does not");
            }
            if (!isFinite(bone->m_offsets[entry])) {
                return fail(ShapeErrorCode::BAD_BONE_SHAPE, nodeName + " has an offset that is not finite");
            }
            driven.m_offsets.push_back(BoneOffset{
                .m_target = static_cast<std::size_t>(target - targetNames.begin()),
                .m_offset = bone->m_offsets[entry]});
        }
        result->m_drivenNodes.push_back(driven.m_node);
        result->m_bones.push_back(std::move(driven));
    }
    result->reset();
    return Result::success(std::move(result));
}

std::span<const std::string> CharacterShape::parameters() const noexcept {
    return m_parameters;
}

std::optional<std::size_t> CharacterShape::findParameter(std::string_view name) const {
    const auto found = std::find(m_parameters.begin(), m_parameters.end(), name);
    if (found == m_parameters.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - m_parameters.begin());
}

float CharacterShape::value(std::size_t parameter) const noexcept {
    return parameter < m_values.size() ? m_values[parameter] : 0.0f;
}

float CharacterShape::baseValue(std::size_t parameter) const noexcept {
    return parameter < m_baseValues.size() ? m_baseValues[parameter] : 0.0f;
}

bool CharacterShape::setValue(std::size_t parameter, float value) {
    if (parameter >= m_values.size() || !std::isfinite(value)) {
        return false;
    }
    m_values[parameter] = std::clamp(value, 0.0f, 1.0f);
    writeWeights(parameter);
    return true;
}

void CharacterShape::reset() {
    for (std::size_t parameter = 0; parameter < m_values.size(); ++parameter) {
        m_values[parameter] = m_baseValues[parameter];
        writeWeights(parameter);
    }
}

std::span<const std::uint32_t> CharacterShape::drivenNodes() const noexcept {
    return m_drivenNodes;
}

void CharacterShape::applyToPose(std::span<Junk::Core::Transform> pose) const {
    for (const DrivenBone& bone : m_bones) {
        if (bone.m_node >= pose.size()) {
            continue;
        }
        Junk::Core::Vec3 moved{};
        for (const BoneOffset& offset : bone.m_offsets) {
            moved = moved + offset.m_offset * m_targetWeights[offset.m_target];
        }
        pose[bone.m_node].translation = pose[bone.m_node].translation + moved;
    }
}

bool CharacterShape::attach(Junk::SceneAnimation::SceneAnimator& animator) const {
    return animator.setPoseStage(
        [this](const Junk::SceneAnimation::PoseStageInput& input) { applyToPose(input.m_pose); }, m_drivenNodes);
}

void CharacterShape::writeWeights(std::size_t parameter) {
    const float base = m_baseValues[parameter];
    const float value = m_values[parameter];
    const std::size_t raise = parameter * TARGETS_PER_PARAMETER + RAISE;
    const std::size_t lower = parameter * TARGETS_PER_PARAMETER + LOWER;
    m_targetWeights[raise] = value > base ? (value - base) / (1.0f - base) : 0.0f;
    m_targetWeights[lower] = value < base ? (base - value) / base : 0.0f;
    const std::span<float> weights = m_scene.morphWeights(m_meshEntity);
    for (const std::size_t target : {raise, lower}) {
        if (m_targetIndices[target] && *m_targetIndices[target] < weights.size()) {
            weights[*m_targetIndices[target]] = m_targetWeights[target];
        }
    }
}

}  // namespace MakersDozen::Character
