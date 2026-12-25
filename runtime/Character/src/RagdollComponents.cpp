#include "MakersDozen/Character/RagdollComponents.h"

#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace MakersDozen::Character {

namespace {

using Junk::Components::property;
using Junk::Components::PropertyBinding;
using Junk::Components::PropertyType;
using Junk::Components::PropertyValue;

constexpr std::string_view CAPSULE_NAME = "capsule";
constexpr std::string_view BOX_NAME = "box";
constexpr std::string_view SWING_TWIST_NAME = "swingTwist";
constexpr std::string_view HINGE_NAME = "hinge";

PropertyBinding<RagdollBodyComponent> shapeProperty() {
    return property<RagdollBodyComponent>(
        "shape",
        PropertyType::STRING,
        [](const RagdollBodyComponent& body) -> PropertyValue {
            return std::string(body.m_shape == BodyShape::BOX ? BOX_NAME : CAPSULE_NAME);
        },
        [](RagdollBodyComponent& body, const PropertyValue& value) {
            const std::string& text = std::get<std::string>(value);
            if (text == CAPSULE_NAME) {
                body.m_shape = BodyShape::CAPSULE;
                return true;
            }
            if (text == BOX_NAME) {
                body.m_shape = BodyShape::BOX;
                return true;
            }
            return false;
        });
}

PropertyBinding<RagdollJointComponent> kindProperty() {
    return property<RagdollJointComponent>(
        "kind",
        PropertyType::STRING,
        [](const RagdollJointComponent& joint) -> PropertyValue {
            return std::string(joint.m_kind == JointKind::HINGE ? HINGE_NAME : SWING_TWIST_NAME);
        },
        [](RagdollJointComponent& joint, const PropertyValue& value) {
            const std::string& text = std::get<std::string>(value);
            if (text == SWING_TWIST_NAME) {
                joint.m_kind = JointKind::SWING_TWIST;
                return true;
            }
            if (text == HINGE_NAME) {
                joint.m_kind = JointKind::HINGE;
                return true;
            }
            return false;
        });
}

}  // namespace

bool registerRagdollComponents(Junk::Components::ComponentRegistry& registry) {
    std::vector<PropertyBinding<RagdollBodyComponent>> body{
        property("name", &RagdollBodyComponent::m_name),
        property("parent", &RagdollBodyComponent::m_parent),
        shapeProperty(),
        property("center", &RagdollBodyComponent::m_center),
        property("rotation", &RagdollBodyComponent::m_rotation),
        property("radius", &RagdollBodyComponent::m_radius),
        property("halfHeight", &RagdollBodyComponent::m_halfHeight),
        property("halfExtents", &RagdollBodyComponent::m_halfExtents),
        property("mass", &RagdollBodyComponent::m_mass)};
    std::vector<PropertyBinding<RagdollJointComponent>> joint{
        kindProperty(),
        property("axis", &RagdollJointComponent::m_axis),
        property("planeAxis", &RagdollJointComponent::m_planeAxis),
        property("minAngle", &RagdollJointComponent::m_minAngle),
        property("maxAngle", &RagdollJointComponent::m_maxAngle),
        property("swingCenter", &RagdollJointComponent::m_swingCenter),
        property("planeHalfCone", &RagdollJointComponent::m_planeHalfCone),
        property("normalHalfCone", &RagdollJointComponent::m_normalHalfCone),
        property("motorTorque", &RagdollJointComponent::m_motorTorque)};
    if (!registry.registerComponent<RagdollBodyComponent>(std::string(RAGDOLL_BODY_TYPE), std::move(body))) {
        return false;
    }
    return registry.registerComponent<RagdollJointComponent>(std::string(RAGDOLL_JOINT_TYPE), std::move(joint));
}

}  // namespace MakersDozen::Character
