#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Junk/Animation/AnimationLibrary.h"
#include "Junk/Assets/AssetBytes.h"
#include "Junk/Assets/Pack.h"
#include "Junk/Components/ComponentRegistry.h"
#include "Junk/Cook/Cooker.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Character/RagdollComponents.h"
#include "MakersDozen/Character/RagdollDescription.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"
#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Gltf/CharacterGltf.h"
#include "RagdollTestRig.h"

namespace MakersDozen::Ragdoll {
namespace {

constexpr float STEP = 1.0f / 60.0f;

[[nodiscard]] std::optional<std::vector<std::byte>> noResource(const std::string&) {
    return std::nullopt;
}

TEST(RagdollFromBuildTest, AnMdCharacterCooksIntoARagdollThatFallsAndRests) {
    auto model = Tools::Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
    ASSERT_TRUE(model) << model.error().m_message;
    auto regions = Tools::Surface::loadImage(
        std::filesystem::path(MD_TEST_ANNY_MODEL).parent_path() / Tools::Build::SKIN_REGIONS_FILE);
    ASSERT_TRUE(regions) << regions.error().m_message;
    auto wardrobe = Tools::Surface::Wardrobe::create(MD_TEST_WARDROBE);
    ASSERT_TRUE(wardrobe) << wardrobe.error().m_message;
    auto spec = Tools::Character::parseCharacterSpec(R"({"formatVersion": 1, "name": "tumbler"})");
    ASSERT_TRUE(spec) << spec.error().m_message;
    const Tools::Build::BuildResources resources{
        .m_model = model.value().get(), .m_skinRegions = &regions.value(), .m_wardrobe = wardrobe.value().get()};
    const auto built = Tools::Build::buildCharacter(spec.value(), resources, ".");
    ASSERT_TRUE(built) << built.error().m_message;
    const auto glb = Tools::Gltf::writeCharacterGlb(built.value().m_asset);
    ASSERT_TRUE(glb) << glb.error().m_message;

    Junk::Cook::CookOptions options;
    options.m_textureMode = Junk::Cook::TextureMode::RGBA8;
    const auto cooked = Junk::Cook::cookScene(
        Junk::Cook::CookInput{.m_asset = glb.value(), .m_readResource = noResource},
        options,
        Junk::Cook::CookResources{.m_jobs = 1});
    ASSERT_TRUE(cooked) << cooked.error().m_message;
    Junk::Assets::PackReadResult pack =
        Junk::Assets::Pack::read(Junk::Assets::OwnedAssetBytes::create(cooked.value().m_pack));
    ASSERT_TRUE(pack) << Junk::Assets::describe(pack.error());

    const std::size_t nodeCount = pack.value().nodes().size();
    const std::unique_ptr<Junk::Render::SceneGraph> scene =
        Junk::Render::SceneGraph::create(static_cast<std::uint32_t>(nodeCount));
    const std::unique_ptr<Junk::Components::ComponentRegistry> registry =
        Junk::Components::ComponentRegistry::create(scene.get());
    ASSERT_TRUE(Character::registerRagdollComponents(*registry));
    std::vector<Junk::Render::Entity> nodes;
    for (std::size_t node = 0; node < nodeCount; ++node) {
        nodes.push_back(scene->createEntity().value());
    }
    const Junk::Components::InstantiateReport report = registry->instantiate(pack.value(), nodes);
    EXPECT_EQ(report.m_instantiated, 31u);
    EXPECT_TRUE(report.m_unknownTypes.empty());
    EXPECT_TRUE(report.m_mismatchedProperties.empty());

    const Junk::Animation::AnimationLibrary library = Junk::Animation::readAnimationLibrary(pack.value());
    const auto description = Character::readRagdoll(*registry, library.m_rig, nodes);
    ASSERT_TRUE(description) << description.error().m_message;
    ASSERT_EQ(description.value().m_parts.size(), 16u);

    const std::unique_ptr<Junk::Physics::PhysicsWorld> world = Testing::worldWithFloor();
    RagdollSettings settings;
    settings.m_mode = PartMode::LIMP;
    const std::unique_ptr<ActiveRagdoll> ragdoll =
        ActiveRagdoll::create(*world, description.value(), library.m_rig, library.m_restPose, {}, settings);
    ASSERT_NE(ragdoll, nullptr);
    EXPECT_NEAR(ragdoll->mass(), built.value().m_report.m_mass, 0.01);
    EXPECT_GT(ragdoll->rootHeight(), 0.6f);
    EXPECT_LT(ragdoll->rootHeight(), 1.3f);
    for (int frame = 0; frame < 240; ++frame) {
        ragdoll->drive(library.m_restPose, {}, STEP);
        ASSERT_TRUE(world->step(STEP));
    }
    for (std::uint32_t part = 0; part < ragdoll->partCount(); ++part) {
        const Junk::Core::Transform body = ragdoll->partTransform(part);
        EXPECT_TRUE(std::isfinite(body.translation.y)) << part;
        EXPECT_GT(body.translation.y, 0.0f) << part;
        EXPECT_LT(body.translation.y, 0.6f) << part;
        EXPECT_LT(Junk::Core::length(world->linearVelocity(ragdoll->body(part)).value()), 0.2f) << part;
    }
}

}  // namespace
}  // namespace MakersDozen::Ragdoll
