#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/RagdollComponents.h"

namespace MakersDozen::Character {
namespace {

using Junk::Components::PropertyValue;

class RagdollComponentsTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_scene = Junk::Render::SceneGraph::create(4);
        m_registry = Junk::Components::ComponentRegistry::create(m_scene.get());
        ASSERT_TRUE(registerRagdollComponents(*m_registry));
        m_entity = m_scene->createEntity().value();
    }

    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    Junk::Render::Entity m_entity{};
};

TEST_F(RagdollComponentsTest, BodyPropertiesBindToTheirFields) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.RagdollBody"));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "name", PropertyValue{std::string("shin.L")}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "parent", PropertyValue{std::string("thigh.L")}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "shape", PropertyValue{std::string("box")}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollBody", "center", PropertyValue{Junk::Core::Vec3{0.5f, 1.0f, 2.0f}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollBody", "rotation", PropertyValue{Junk::Core::Vec4{0.0f, 1.0f, 0.0f, 0.0f}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "radius", PropertyValue{0.25}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "halfHeight", PropertyValue{0.125}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollBody", "halfExtents", PropertyValue{Junk::Core::Vec3{0.1f, 0.2f, 0.3f}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "mass", PropertyValue{std::int64_t{4}}));

    const RagdollBodyComponent* body = m_registry->get<RagdollBodyComponent>(m_entity);
    ASSERT_NE(body, nullptr);
    EXPECT_EQ(body->m_name, "shin.L");
    EXPECT_EQ(body->m_parent, "thigh.L");
    EXPECT_EQ(body->m_shape, BodyShape::BOX);
    EXPECT_EQ(body->m_center, (Junk::Core::Vec3{0.5f, 1.0f, 2.0f}));
    EXPECT_EQ(body->m_rotation.y, 1.0f);
    EXPECT_EQ(body->m_radius, 0.25f);
    EXPECT_EQ(body->m_halfHeight, 0.125f);
    EXPECT_EQ(body->m_halfExtents, (Junk::Core::Vec3{0.1f, 0.2f, 0.3f}));
    EXPECT_EQ(body->m_mass, 4.0f);
    EXPECT_EQ(
        m_registry->property(m_entity, "md.RagdollBody", "shape"), std::optional<PropertyValue>{std::string("box")});
}

TEST_F(RagdollComponentsTest, JointPropertiesBindToTheirFields) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.RagdollJoint"));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "kind", PropertyValue{std::string("hinge")}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollJoint", "axis", PropertyValue{Junk::Core::Vec3{0.0f, 0.0f, 1.0f}}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollJoint", "planeAxis", PropertyValue{Junk::Core::Vec3{1.0f, 0.0f, 0.0f}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "minAngle", PropertyValue{-0.5}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "maxAngle", PropertyValue{2.0}));
    EXPECT_TRUE(m_registry->setProperty(
        m_entity, "md.RagdollJoint", "swingCenter", PropertyValue{Junk::Core::Vec4{0.6f, 0.0f, 0.0f, 0.8f}}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "planeHalfCone", PropertyValue{0.75}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "normalHalfCone", PropertyValue{0.25}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "motorTorque", PropertyValue{90.0}));

    const RagdollJointComponent* joint = m_registry->get<RagdollJointComponent>(m_entity);
    ASSERT_NE(joint, nullptr);
    EXPECT_EQ(joint->m_kind, JointKind::HINGE);
    EXPECT_EQ(joint->m_axis, (Junk::Core::Vec3{0.0f, 0.0f, 1.0f}));
    EXPECT_EQ(joint->m_planeAxis, (Junk::Core::Vec3{1.0f, 0.0f, 0.0f}));
    EXPECT_EQ(joint->m_minAngle, -0.5f);
    EXPECT_EQ(joint->m_maxAngle, 2.0f);
    EXPECT_EQ(joint->m_swingCenter, (Junk::Core::Vec4{0.6f, 0.0f, 0.0f, 0.8f}));
    EXPECT_EQ(joint->m_planeHalfCone, 0.75f);
    EXPECT_EQ(joint->m_normalHalfCone, 0.25f);
    EXPECT_EQ(joint->m_motorTorque, 90.0f);
    EXPECT_EQ(
        m_registry->property(m_entity, "md.RagdollJoint", "kind"), std::optional<PropertyValue>{std::string("hinge")});
}

TEST_F(RagdollComponentsTest, RefusesUnknownShapeAndKindNames) {
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.RagdollBody"));
    ASSERT_TRUE(m_registry->addComponent(m_entity, "md.RagdollJoint"));
    EXPECT_FALSE(m_registry->setProperty(m_entity, "md.RagdollBody", "shape", PropertyValue{std::string("sphere")}));
    EXPECT_FALSE(m_registry->setProperty(m_entity, "md.RagdollJoint", "kind", PropertyValue{std::string("ball")}));
    EXPECT_EQ(m_registry->get<RagdollBodyComponent>(m_entity)->m_shape, BodyShape::CAPSULE);
    EXPECT_EQ(m_registry->get<RagdollJointComponent>(m_entity)->m_kind, JointKind::SWING_TWIST);
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "kind", PropertyValue{std::string("hinge")}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollJoint", "kind", PropertyValue{std::string("swingTwist")}));
    EXPECT_EQ(m_registry->get<RagdollJointComponent>(m_entity)->m_kind, JointKind::SWING_TWIST);
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "shape", PropertyValue{std::string("box")}));
    EXPECT_TRUE(m_registry->setProperty(m_entity, "md.RagdollBody", "shape", PropertyValue{std::string("capsule")}));
    EXPECT_EQ(m_registry->get<RagdollBodyComponent>(m_entity)->m_shape, BodyShape::CAPSULE);
}

TEST_F(RagdollComponentsTest, RegisteringTwiceFails) {
    EXPECT_FALSE(registerRagdollComponents(*m_registry));
}

}  // namespace
}  // namespace MakersDozen::Character
