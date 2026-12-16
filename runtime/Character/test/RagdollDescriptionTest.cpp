#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/RagdollDescription.h"

namespace MakersDozen::Character {
namespace {

using Junk::Assets::NO_INDEX;

class RagdollDescriptionTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_scene = Junk::Render::SceneGraph::create(8);
        m_registry = Junk::Components::ComponentRegistry::create(m_scene.get());
        ASSERT_TRUE(registerRagdollComponents(*m_registry));
        m_rig.m_parents = {NO_INDEX, 0, 1, 2, 1};
        for (std::size_t node = 0; node < m_rig.m_parents.size(); ++node) {
            m_nodes.push_back(m_scene->createEntity().value());
        }
        addBody(1, "pelvis", "");
        addBody(2, "thigh", "pelvis");
        addJoint(2);
        addBody(3, "shin", "thigh");
        addJoint(3);
    }

    RagdollBodyComponent* addBody(std::uint32_t node, const std::string& name, const std::string& parent) {
        RagdollBodyComponent body;
        body.m_name = name;
        body.m_parent = parent;
        body.m_radius = 0.05f;
        body.m_halfHeight = 0.1f;
        body.m_mass = 2.0f;
        return m_registry->add(m_nodes[node], body);
    }

    void addJoint(std::uint32_t node) {
        RagdollJointComponent joint;
        joint.m_motorTorque = 10.0f;
        m_registry->add(m_nodes[node], joint);
    }

    [[nodiscard]] RagdollErrorCode refusal() {
        const auto description = readRagdoll(*m_registry, m_rig, m_nodes);
        EXPECT_FALSE(description);
        return description ? RagdollErrorCode::NO_BODIES : description.error().m_code;
    }

    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    Junk::Animation::Rig m_rig;
    std::vector<Junk::Render::Entity> m_nodes;
};

TEST_F(RagdollDescriptionTest, ReadsPartsInNodeOrderWithTheirParentsAndJoints) {
    const auto description = readRagdoll(*m_registry, m_rig, m_nodes);
    ASSERT_TRUE(description) << description.error().m_message;
    const std::vector<RagdollPart>& parts = description.value().m_parts;
    ASSERT_EQ(parts.size(), 3u);
    EXPECT_EQ(parts[0].m_node, 1u);
    EXPECT_EQ(parts[0].m_body.m_name, "pelvis");
    EXPECT_FALSE(parts[0].m_parent);
    EXPECT_FALSE(parts[0].m_joint);
    EXPECT_EQ(parts[1].m_node, 2u);
    EXPECT_EQ(parts[1].m_parent, std::optional<std::uint32_t>{0});
    ASSERT_TRUE(parts[1].m_joint);
    EXPECT_EQ(parts[1].m_joint->m_motorTorque, 10.0f);
    EXPECT_EQ(parts[2].m_node, 3u);
    EXPECT_EQ(parts[2].m_parent, std::optional<std::uint32_t>{1});
    EXPECT_EQ(parts[2].m_body.m_mass, 2.0f);
}

TEST_F(RagdollDescriptionTest, RefusesARigWithoutBodies) {
    for (const Junk::Render::Entity node : m_nodes) {
        m_registry->remove<RagdollBodyComponent>(node);
    }
    EXPECT_EQ(refusal(), RagdollErrorCode::NO_BODIES);
}

TEST_F(RagdollDescriptionTest, RefusesASecondRoot) {
    addBody(4, "spare", "");
    EXPECT_EQ(refusal(), RagdollErrorCode::ROOT_COUNT);
}

TEST_F(RagdollDescriptionTest, RefusesARootBelowAnotherBody) {
    m_registry->get<RagdollBodyComponent>(m_nodes[1])->m_parent = "thigh";
    addJoint(1);
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_parent = "";
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_PARENT);
}

TEST_F(RagdollDescriptionTest, RefusesAParentThatIsNotAbove) {
    addBody(4, "arm", "shin");
    addJoint(4);
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_PARENT);
}

TEST_F(RagdollDescriptionTest, RefusesAnUnknownParent) {
    m_registry->get<RagdollBodyComponent>(m_nodes[3])->m_parent = "knee";
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_PARENT);
}

TEST_F(RagdollDescriptionTest, RefusesADuplicateName) {
    m_registry->get<RagdollBodyComponent>(m_nodes[3])->m_name = "thigh";
    EXPECT_EQ(refusal(), RagdollErrorCode::DUPLICATE_NAME);
}

TEST_F(RagdollDescriptionTest, RefusesABodyWithoutAJoint) {
    m_registry->remove<RagdollJointComponent>(m_nodes[3]);
    EXPECT_EQ(refusal(), RagdollErrorCode::MISSING_JOINT);
}

TEST_F(RagdollDescriptionTest, RefusesABodyWithoutMassOrSize) {
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_mass = 0.0f;
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_BODY);
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_mass = 1.0f;
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_shape = BodyShape::BOX;
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_halfExtents = Junk::Core::Vec3{0.1f, 0.0f, 0.1f};
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_BODY);
    m_registry->get<RagdollBodyComponent>(m_nodes[2])->m_halfExtents = Junk::Core::Vec3{0.1f, 0.1f, 0.1f};
    EXPECT_TRUE(readRagdoll(*m_registry, m_rig, m_nodes));
    m_registry->get<RagdollBodyComponent>(m_nodes[3])->m_radius = -1.0f;
    EXPECT_EQ(refusal(), RagdollErrorCode::BAD_BODY);
}

}  // namespace
}  // namespace MakersDozen::Character
