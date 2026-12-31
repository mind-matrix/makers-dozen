#pragma once

#include <memory>

#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/PostProcess.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/Application.h"
#include "Junk/Runtime/LoadProgress.h"
#include "Junk/Runtime/SceneInterface.h"
#include "MakersDozen/Creator/Character.h"
#include "Player.h"
#include "Stage.h"

namespace MakersDozen::CharacterGame {

/// The least a game needs for characters: one that the player steers, one that walks around in a circle, and one that
/// waves when another comes by.
class GameScene final : public Junk::Runtime::SceneInterface {
public:
    [[nodiscard]] static std::unique_ptr<GameScene> create(Junk::Runtime::MainSceneSetup& setup);

    void onLoad(Junk::Runtime::SceneContext& context) override;
    [[nodiscard]] Junk::Runtime::LoadProgress onLoadUpdate(Junk::Runtime::SceneContext& context) override;
    void onEnter(Junk::Runtime::SceneContext& context) override;
    void onUpdate(Junk::Runtime::SceneContext& context, const Junk::Runtime::FrameUpdate& update) override;
    void onRender(Junk::Runtime::SceneContext& context, const Junk::Runtime::RenderFrame& frame) override;
    void onExit(Junk::Runtime::SceneContext& context) override;
    void onUnload(Junk::Runtime::SceneContext& context) override;

private:
    GameScene() = default;

    bool createRenderer(Junk::Runtime::SceneContext& context);
    bool createCharacters();
    void walk(float seconds);
    void greet(float seconds);

    std::unique_ptr<Junk::Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Junk::Render::PostProcessChain> m_postProcess;
    std::unique_ptr<Junk::Render::SceneGraph> m_graph;
    std::unique_ptr<Stage> m_stage;
    std::unique_ptr<Creator::CharacterKit> m_kit;
    std::unique_ptr<Creator::Character> m_walker;
    std::unique_ptr<Creator::Character> m_greeter;
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<Player> m_player;
    float m_pixelsPerMetre = 1000.0f;
    /// How far the walker has come around its circle, in radians.
    float m_around = 0.0f;
    bool m_hasGreeted = false;
    bool m_isReady = false;
};

}  // namespace MakersDozen::CharacterGame
