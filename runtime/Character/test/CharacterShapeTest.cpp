#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Assets/JunkFormat.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Render/MorphTargets.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/SceneAnimation/SceneAnimator.h"
#include "MakersDozen/Character/CharacterShape.h"
#include "MakersDozen/Character/ShapeComponents.h"

namespace MakersDozen::Character {
namespace {

using Junk::Core::Vec3;
using ::testing::ElementsAre;
using ::testing::FloatEq;

constexpr std::uint32_t ROOT = 0;
constexpr std::uint32_t HIP = 1;
constexpr std::uint32_t HEAD = 2;
constexpr std::size_t HEIGHT = 0;
constexpr std::size_t WEIGHT = 1;
constexpr float TOLERANCE = 1e-6f;
const Vec3 HIP_REST{0.0f, 1.0f, 0.0f};
const Vec3 HEAD_REST{0.0f, 0.5f, 0.0f};
const Vec3 HIP_RAISED{0.0f, 0.2f, 0.0f};
const Vec3 HIP_LOWERED{0.0f, -0.1f, 0.0f};
const Vec3 HEAD_HEAVIER{0.1f, 0.0f, 0.0f};

void expectNear(const Vec3& actual, const Vec3& expected) {
    EXPECT_NEAR(actual.x, expected.x, TOLERANCE);
    EXPECT_NEAR(actual.y, expected.y, TOLERANCE);
    EXPECT_NEAR(actual.z, expected.z, TOLERANCE);
}

class CharacterShapeTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_scene = Junk::Render::SceneGraph::create(8);
        m_registry = Junk::Components::ComponentRegistry::create(m_scene.get());
        ASSERT_TRUE(registerShapeComponents(*m_registry));
        for (int node = 0; node < 3; ++node) {
            m_nodes.push_back(m_scene->createEntity().value());
        }
        m_mesh = m_scene->createEntity().value();
        ASSERT_TRUE(m_scene->setComponent(m_mesh, Junk::Render::MorphWeights{.weights = {0.0f, 0.0f, 0.0f, 0.0f}}));

        CharacterShapeComponent shape;
        shape.m_parameters = {"height", "weight"};
        shape.m_values = {0.5f, 0.0f};
        shape.m_raiseTargets = {"height_raise", "weight_raise"};
        shape.m_lowerTargets = {"height_lower", ""};
        m_registry->add(m_nodes[ROOT], shape);
        BoneShapeComponent hip;
        hip.m_targets = {"height_raise", "height_lower"};
        hip.m_offsets = {HIP_RAISED, HIP_LOWERED};
        m_registry->add(m_nodes[HIP], hip);
        BoneShapeComponent head;
        head.m_targets = {"weight_raise"};
        head.m_offsets = {HEAD_HEAVIER};
        m_registry->add(m_nodes[HEAD], head);
    }

    [[nodiscard]] Junk::Core::Result<std::unique_ptr<CharacterShape>, ShapeError> create() {
        return CharacterShape::create(
            *m_registry, *m_scene, m_nodes, m_mesh, [this](std::string_view name) -> std::optional<std::uint32_t> {
                const auto found = m_targets.find(std::string(name));
                if (found == m_targets.end()) {
                    return std::nullopt;
                }
                return found->second;
            });
    }

    [[nodiscard]] std::unique_ptr<CharacterShape> shape() {
        auto created = create();
        EXPECT_TRUE(created) << (created ? "" : created.error().m_message);
        return created ? std::move(created.value()) : nullptr;
    }

    [[nodiscard]] ShapeErrorCode refusal() {
        auto created = create();
        EXPECT_FALSE(created);
        return created ? ShapeErrorCode::NO_SHAPE : created.error().m_code;
    }

    [[nodiscard]] CharacterShapeComponent& shapeComponent() {
        return *m_registry->get<CharacterShapeComponent>(m_nodes[ROOT]);
    }

    [[nodiscard]] BoneShapeComponent& hipComponent() {
        return *m_registry->get<BoneShapeComponent>(m_nodes[HIP]);
    }

    [[nodiscard]] std::vector<Junk::Core::Transform> restPose() const {
        return {
            Junk::Core::Transform{},
            Junk::Core::Transform{.translation = HIP_REST},
            Junk::Core::Transform{.translation = HEAD_REST}};
    }

    std::unique_ptr<Junk::Render::SceneGraph> m_scene;
    std::unique_ptr<Junk::Components::ComponentRegistry> m_registry;
    std::vector<Junk::Render::Entity> m_nodes;
    Junk::Render::Entity m_mesh{};
    std::map<std::string, std::uint32_t> m_targets{{"height_raise", 0}, {"height_lower", 1}, {"weight_raise", 3}};
};

TEST_F(CharacterShapeTest, StartsAtItsBaseValuesWithNoTargetWeighted) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);

    EXPECT_THAT(shape->parameters(), ElementsAre("height", "weight"));
    EXPECT_EQ(shape->value(HEIGHT), 0.5f);
    EXPECT_EQ(shape->baseValue(HEIGHT), 0.5f);
    EXPECT_EQ(shape->value(WEIGHT), 0.0f);
    EXPECT_THAT(m_scene->morphWeights(m_mesh), ElementsAre(0.0f, 0.0f, 0.0f, 0.0f));
}

TEST_F(CharacterShapeTest, FindsParametersByName) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);

    EXPECT_EQ(shape->findParameter("weight"), std::optional<std::size_t>{WEIGHT});
    EXPECT_EQ(shape->findParameter("age"), std::nullopt);
}

TEST_F(CharacterShapeTest, RaisingAValueWeighsItsRaiseTargetByTheShareOfTheWayUp) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);

    EXPECT_TRUE(shape->setValue(HEIGHT, 0.75f));
    EXPECT_TRUE(shape->setValue(WEIGHT, 0.25f));

    EXPECT_EQ(shape->value(HEIGHT), 0.75f);
    EXPECT_THAT(m_scene->morphWeights(m_mesh), ElementsAre(FloatEq(0.5f), 0.0f, 0.0f, FloatEq(0.25f)));
}

TEST_F(CharacterShapeTest, LoweringAValueWeighsItsLowerTargetByTheShareOfTheWayDown) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);
    ASSERT_TRUE(shape->setValue(HEIGHT, 1.0f));

    EXPECT_TRUE(shape->setValue(HEIGHT, 0.125f));

    EXPECT_THAT(m_scene->morphWeights(m_mesh), ElementsAre(0.0f, FloatEq(0.75f), 0.0f, 0.0f));
}

TEST_F(CharacterShapeTest, ClampsValuesAndRefusesOthers) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);

    EXPECT_TRUE(shape->setValue(HEIGHT, 2.0f));
    EXPECT_EQ(shape->value(HEIGHT), 1.0f);
    EXPECT_TRUE(shape->setValue(WEIGHT, -1.0f));
    EXPECT_EQ(shape->value(WEIGHT), 0.0f);
    EXPECT_FALSE(shape->setValue(HEIGHT, std::nanf("")));
    EXPECT_FALSE(shape->setValue(2, 0.5f));

    EXPECT_EQ(shape->value(HEIGHT), 1.0f);
    EXPECT_THAT(m_scene->morphWeights(m_mesh), ElementsAre(FloatEq(1.0f), 0.0f, 0.0f, 0.0f));
}

TEST_F(CharacterShapeTest, ResetReturnsEveryValueToItsBase) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);
    ASSERT_TRUE(shape->setValue(HEIGHT, 0.0f));
    ASSERT_TRUE(shape->setValue(WEIGHT, 1.0f));

    shape->reset();

    EXPECT_EQ(shape->value(HEIGHT), 0.5f);
    EXPECT_EQ(shape->value(WEIGHT), 0.0f);
    EXPECT_THAT(m_scene->morphWeights(m_mesh), ElementsAre(0.0f, 0.0f, 0.0f, 0.0f));
}

TEST_F(CharacterShapeTest, BonesMoveByTheirOffsetsWeightedLikeTheirTargets) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);
    std::vector<Junk::Core::Transform> pose = restPose();
    ASSERT_TRUE(shape->setValue(HEIGHT, 0.25f));
    ASSERT_TRUE(shape->setValue(WEIGHT, 1.0f));

    shape->applyToPose(pose);

    EXPECT_THAT(shape->drivenNodes(), ElementsAre(HIP, HEAD));
    expectNear(pose[ROOT].translation, Vec3{});
    expectNear(pose[HIP].translation, Vec3{0.0f, 0.95f, 0.0f});
    expectNear(pose[HEAD].translation, Vec3{0.1f, 0.5f, 0.0f});
}

TEST_F(CharacterShapeTest, AnAttachedAnimatorPosesTheReshapedBonesOnEveryUpdate) {
    const auto shape = this->shape();
    ASSERT_NE(shape, nullptr);
    Junk::Animation::AnimationLibrary library;
    library.m_rig.m_parents = {Junk::Assets::NO_INDEX, ROOT, HIP};
    library.m_restPose = restPose();
    const auto animator = Junk::SceneAnimation::SceneAnimator::create(library, m_nodes);
    ASSERT_NE(animator, nullptr);
    ASSERT_TRUE(shape->attach(*animator));
    ASSERT_TRUE(shape->setValue(HEIGHT, 1.0f));

    ASSERT_TRUE(animator->update(*m_scene, 1.0f / 60.0f));
    ASSERT_TRUE(animator->update(*m_scene, 1.0f / 60.0f));

    expectNear(m_scene->localTransform(m_nodes[HIP])->translation, Vec3{0.0f, 1.2f, 0.0f});
    expectNear(m_scene->localTransform(m_nodes[HEAD])->translation, HEAD_REST);
}

TEST_F(CharacterShapeTest, RefusesNodesWithoutAShape) {
    m_registry->remove<CharacterShapeComponent>(m_nodes[ROOT]);

    EXPECT_EQ(refusal(), ShapeErrorCode::NO_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesASecondShape) {
    const CharacterShapeComponent second = shapeComponent();
    m_registry->add(m_nodes[HEAD], second);

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesListsOfDifferentLengths) {
    shapeComponent().m_lowerTargets.pop_back();

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesARepeatedParameter) {
    shapeComponent().m_parameters[WEIGHT] = "height";

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesABaseValueOutsideZeroToOne) {
    shapeComponent().m_values[WEIGHT] = 1.5f;

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesATargetTheMeshLacks) {
    m_targets.erase("height_lower");

    EXPECT_EQ(refusal(), ShapeErrorCode::MISSING_TARGET);
}

TEST_F(CharacterShapeTest, RefusesATargetBeyondTheMeshEntitysWeights) {
    m_targets["weight_raise"] = 4;

    EXPECT_EQ(refusal(), ShapeErrorCode::MISSING_TARGET);
}

TEST_F(CharacterShapeTest, RefusesABoneOffsetForATargetTheShapeLacks) {
    hipComponent().m_targets[1] = "age_raise";

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_BONE_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesABoneShapeWithoutAnOffsetPerTarget) {
    hipComponent().m_offsets.pop_back();

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_BONE_SHAPE);
}

TEST_F(CharacterShapeTest, RefusesAnOffsetThatIsNotFinite) {
    hipComponent().m_offsets[0].y = std::nanf("");

    EXPECT_EQ(refusal(), ShapeErrorCode::BAD_BONE_SHAPE);
}

}  // namespace
}  // namespace MakersDozen::Character
