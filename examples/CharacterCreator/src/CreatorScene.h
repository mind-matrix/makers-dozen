#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorCommand.h"
#include "CreatorPortInterface.h"
#include "ExportWish.h"
#include "ItemStage.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/PostProcess.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/MainScene.h"
#include "Junk/Runtime/SceneInterface.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterExport.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Studio.h"
#include "MakersDozen/Riding/RiderFigure.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "PortraitCamera.h"
#include "QualityKeeper.h"
#include "TestGround.h"

namespace MakersDozen::CharacterCreator {

/// A studio with one character in it, made and moved by the commands of its port (`CreatorCommand`).
class CreatorScene final : public Junk::Runtime::SceneInterface {
public:
    /// Returns `nullptr`, after logging the reason, when the command line is wrong.
    [[nodiscard]] static std::unique_ptr<CreatorScene> create(Junk::Runtime::MainSceneSetup& setup);

    void onLoad(Junk::Runtime::SceneContext& context) override;
    [[nodiscard]] Junk::Runtime::LoadProgress onLoadUpdate(Junk::Runtime::SceneContext& context) override;
    void onEnter(Junk::Runtime::SceneContext& context) override;
    void onUpdate(Junk::Runtime::SceneContext& context, const Junk::Runtime::FrameUpdate& update) override;
    void onRender(Junk::Runtime::SceneContext& context, const Junk::Runtime::RenderFrame& frame) override;
    void onExit(Junk::Runtime::SceneContext& context) override;
    void onUnload(Junk::Runtime::SceneContext& context) override;

private:
    /// What the command line says about the tier the device belongs to.
    struct TierChoice {
        /// The tier to take instead.
        std::optional<Junk::Render::QualityTier> m_exact{};
        /// The highest tier to take until high quality is wished for.
        std::optional<Junk::Render::QualityTier> m_most{};
    };

    CreatorScene(std::unique_ptr<CreatorPortInterface> port, const TierChoice& choice);

    /// Reads the tiers that `arguments` names, and takes them out. Returns nothing when one is wrong.
    [[nodiscard]] static std::optional<TierChoice> readTiers(std::vector<std::string_view>& arguments);
    /// Finds out which tier the device belongs to.
    void describeDevice(Junk::Runtime::SceneContext& context);
    /// The tier to draw at.
    [[nodiscard]] Junk::Render::QualityTier wantedTier() const noexcept;
    bool createRenderer(Junk::Runtime::SceneContext& context);
    bool createMotions();
    bool createCharacter();
    /// Sets up the studio and the character anew when another tier is wanted than they are made for.
    void keepTier(Junk::Runtime::SceneContext& context);
    /// Lets go of all that is made for a tier.
    void clearStudio();
    /// Lights the character as in a studio.
    bool createStudio();
    /// Takes the character out to the test ground or back when that is wanted and possible: the motion for it is
    /// fetched the first time.
    void keepPlace();
    /// Fetches and reads what the test ground needs. Returns whether that is there, or nothing while it is on its way.
    [[nodiscard]] std::optional<bool> prepareTest();
    /// Starts the test ground over with a vehicle of `style`, or any.
    void restartTest(std::optional<Vehicles::BodyStyle> style);
    /// Where the camera is and what it sees through.
    void placeCamera(const Junk::Core::Transform& stand);
    [[nodiscard]] Junk::Render::Camera lens() const;
    /// How far the camera is from the character.
    [[nodiscard]] float viewDistance() const;
    [[nodiscard]] std::unique_ptr<Creator::ArrayFile> takeArrays(std::string_view name);
    void obey(Junk::Runtime::SceneContext& context, const CreatorCommand& command);
    void changeFace(std::string_view name, float amount);
    void playClip(std::string_view name, bool loops);
    /// Takes off the garments made from `file`, and says so, when a game brought it. Returns whether there were any.
    bool takeOffGarment(std::string_view file);
    /// Asks for the files the recipe still needs, and reads one that has come: decoding all of them at once would stop
    /// the animation.
    void fetchFiles();
    void showCharacter();
    /// Goes on writing the character into the file that was asked for, once it is shown completely. `seconds` is how
    /// long the last frame took.
    void exportCharacter(Junk::Runtime::SceneContext& context, float seconds);
    /// Asks for the files `names`, which an export needs, and keeps in `m_exportNeeds` those that have come. Returns
    /// how they stand together.
    [[nodiscard]] FileState gatherForExport(std::span<const std::string> names);
    /// Whether the character shown is the one asked for, down to its last hair.
    [[nodiscard]] bool isSettled() const noexcept;
    void showRecipe(float seconds);
    void frameCharacter(float seconds);
    /// Turns the studio's lights to the camera and darkens its floor under the feet.
    void lightFeet();
    /// Turns the camera around the character, and brings it closer.
    void orbit(float yaw, float pitch);
    void zoom(float factor);
    void drag(const Junk::Runtime::FrameUpdate& update);
    /// Adjusts the quality to a frame that came `seconds` after the one before, and to how hot the device is.
    void keepPace(float seconds);
    void applyQuality();
    /// The share of the width and height of a picture of `size` that is drawn at `level`.
    [[nodiscard]] float renderScale(const QualityLevel& level, const Junk::Platform::SurfaceSize& size) const;
    /// What is drawn of the character at `level` in a picture of `size`, seen from `distance`.
    [[nodiscard]] Creator::ModelDetail
    detailAt(const QualityLevel& level, const Junk::Platform::SurfaceSize& size, float distance) const;
    /// Goes down to a level that draws a picture of `size` in time from where the camera is or will be.
    void expectWork(const Junk::Platform::SurfaceSize& size);
    void fail(std::string_view reason);

    std::unique_ptr<CreatorPortInterface> m_port;
    std::unique_ptr<Junk::Render::MaterialShaderLibrary> m_library;
    std::unique_ptr<Junk::Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Junk::Render::PostProcessChain> m_postProcess;
    std::unique_ptr<Junk::Render::SceneGraph> m_graph;
    Junk::Render::Entity m_cameraEntity{};
    std::unique_ptr<Creator::Studio> m_studio;
    std::unique_ptr<Creator::ArrayFile> m_bodyFile;
    std::unique_ptr<Creator::ArrayFile> m_motionFile;
    std::unique_ptr<Creator::BodySpace> m_space;
    std::unique_ptr<Creator::MotionLibrary> m_motions;
    std::unique_ptr<Creator::Animator> m_animator;
    std::unique_ptr<Creator::CharacterModel> m_model;
    std::unique_ptr<ItemStage> m_items;
    /// How many clips the creator has besides those that go with items.
    std::size_t m_clipCount = 0;
    std::array<std::size_t, 2> m_feet{};
    /// Whether the character is to be on the test ground, which there is while it is, and the motion for it.
    bool m_wantsTest = false;
    std::array<std::unique_ptr<Creator::ArrayFile>, 2> m_testFiles{};
    std::shared_ptr<const Roaming::RoamingMotion> m_roaming;
    std::unique_ptr<Riding::RiderFigure> m_figure;
    std::mt19937 m_random{std::random_device{}()};
    std::unique_ptr<TestGround> m_test;

    Creator::CharacterRecipe m_recipe{};
    std::optional<Creator::CharacterRecipe> m_shown;
    std::vector<std::string> m_awaited;
    Creator::Expression m_expression{};
    float m_stillSeconds = 0.0f;
    bool m_refines = false;
    /// What to export next, the files that it needs, and the export under way with the percentage last reported.
    std::optional<ExportWish> m_exportAsked;
    Creator::PictureFiles m_exportNeeds;
    std::unique_ptr<Creator::CharacterExport> m_export;
    std::string m_exportFile;
    int m_exportPercent = -1;
    bool m_failed = false;

    PortraitCamera m_camera;
    ClearArea m_area{};
    float m_spin = 0.0f;
    /// The tier the command line asks for, then the one used.
    TierChoice m_tierChoice{};
    Junk::Render::QualityTier m_ownTier = Junk::Render::QualityTier::LOW;
    /// The tier that the studio and the character are made for.
    Junk::Render::QualityTier m_tier = Junk::Render::QualityTier::LOW;
    QualityKeeper m_quality;
    /// The highest share of the picture's size the heat of the device allows, and how long ago it was read.
    float m_coolScale = 1.0f;
    float m_sinceCool = 0.0f;
    std::optional<Junk::Core::Vec2> m_dragFrom;
    bool m_dragPans = false;
};

}  // namespace MakersDozen::CharacterCreator
