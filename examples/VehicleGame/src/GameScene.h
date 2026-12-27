#pragma once

#include <memory>

#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/PostProcess.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/FixedStep.h"
#include "Junk/Runtime/MainScene.h"
#include "Junk/Runtime/SceneInterface.h"
#include "MakersDozen/Driving/ChaseCamera.h"
#include "MakersDozen/Driving/Course.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/DriverInput.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "Traffic.h"

namespace MakersDozen::VehicleGame {

/// The least a game needs for vehicles: one that the player drives, and a road full of others to weave through and to
/// crash into. R repairs the player's.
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

    [[nodiscard]] bool createRenderer(Junk::Runtime::SceneContext& context);
    [[nodiscard]] bool createRoad();
    [[nodiscard]] bool createPlayer();
    void step(float seconds);
    /// Puts the player's vehicle back on the road where it is, as new.
    void recover();

    std::unique_ptr<Junk::Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Junk::Render::PostProcessChain> m_postProcess;
    std::unique_ptr<Junk::Render::SceneGraph> m_graph;
    Junk::Render::Entity m_cameraEntity{};
    std::unique_ptr<Junk::Physics::PhysicsWorld> m_world;
    std::unique_ptr<Junk::Runtime::FixedStepAccumulator> m_steps;
    std::unique_ptr<Vehicles::Showroom> m_place;
    std::unique_ptr<Vehicles::VehicleKit> m_kit;
    std::unique_ptr<Driving::Course> m_road;
    std::unique_ptr<Traffic> m_traffic;
    std::unique_ptr<Vehicles::Vehicle> m_vehicle;
    std::unique_ptr<Driving::DrivenVehicle> m_player;
    std::unique_ptr<Driving::DriverInput> m_input;
    Driving::ChaseCamera m_camera;
    /// How long ago the last picture was, in seconds, and how far this one is from the last step to the next.
    float m_seconds = 0.0f;
    float m_share = 1.0f;
    bool m_isReady = false;
};

}  // namespace MakersDozen::VehicleGame
