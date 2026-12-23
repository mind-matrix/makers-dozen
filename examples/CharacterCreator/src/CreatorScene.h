#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "CreatorCommand.h"
#include "CreatorPortInterface.h"
#include "Junk/Core/Vec2.h"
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
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Studio.h"
#include "PortraitCamera.h"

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
    explicit CreatorScene(std::unique_ptr<CreatorPortInterface> port);

    bool createRenderer(Junk::Runtime::SceneContext& context);
    bool createCharacter();
    [[nodiscard]] std::unique_ptr<Creator::ArrayFile> takeArrays(std::string_view name);
    void obey(Junk::Runtime::SceneContext& context, const CreatorCommand& command);
    void changeFace(std::string_view name, float amount);
    void playClip(std::string_view name, bool loops);
    /// Asks for the files the recipe still needs, and reads one that has come: decoding all of them at once would stop
    /// the animation.
    void fetchFiles();
    void showCharacter();
    void showRecipe(float seconds);
    void frameCharacter(float seconds);
    void drag(const Junk::Runtime::FrameUpdate& update);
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
    std::array<std::size_t, 2> m_feet{};

    Creator::CharacterRecipe m_recipe{};
    std::optional<Creator::CharacterRecipe> m_shown;
    std::vector<std::string> m_awaited;
    Creator::Expression m_expression{};
    float m_stillSeconds = 0.0f;
    bool m_refines = false;
    bool m_failed = false;

    PortraitCamera m_camera;
    ClearArea m_area{};
    float m_spin = 0.0f;
    float m_hairShare = 1.0f;
    std::optional<Junk::Core::Vec2> m_dragFrom;
    bool m_dragPans = false;
};

}  // namespace MakersDozen::CharacterCreator
