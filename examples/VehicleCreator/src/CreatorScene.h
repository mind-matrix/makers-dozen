#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "CreatorCommand.h"
#include "CreatorPortInterface.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/Entity.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/PostProcess.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Runtime/MainScene.h"
#include "Junk/Runtime/SceneInterface.h"
#include "MakersDozen/Driving/BoatsInWater.h"
#include "MakersDozen/Vehicles/Showroom.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleKit.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Water/Lake.h"
#include "MakersDozen/Water/WaterSurface.h"
#include "PictureKeeper.h"
#include "ShowCamera.h"
#include "TestTrack.h"

namespace MakersDozen::VehicleCreator {

/// A showroom with one vehicle in it, made by the commands of its port (`CreatorCommand`) and driven on a test track.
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
    CreatorScene(std::unique_ptr<CreatorPortInterface> port, std::optional<Junk::Render::QualityTier> tier);

    /// Chooses the tier the device belongs to, unless the command line has.
    void chooseTier(Junk::Runtime::SceneContext& context);
    bool createRenderer(Junk::Runtime::SceneContext& context);
    void obey(Junk::Runtime::SceneContext& context, const CreatorCommand& command);
    void take(const BroughtFile& file);
    void fit(std::string_view name, float mount);
    void unfit(std::string_view name);
    void open(std::string_view name, float share);
    void light(std::string_view name, float amount);
    void zoom(float factor);
    void orbit(float yaw, float pitch);
    void drag(const Junk::Runtime::FrameUpdate& update);
    /// Brings the vehicle to what the recipe says, unless building the last shape took so long that the picture would
    /// stall.
    void showRecipe(float seconds);
    void reportFacts();
    /// Has the vehicle drawn at the level of detail that was asked for, or otherwise at the one that looks no coarser
    /// where `displayScale` pixels are as large as one of the page's measure, and tells which one it is.
    void keepDetail(float displayScale);
    /// Chooses what is around the vehicle: a test track is never indoors, and what floats is always on water.
    void showPlace();
    /// Has the floor and the shadows reach as far as the vehicle needs.
    void showShadows();
    /// Whether the vehicle is a boat or a seaplane.
    [[nodiscard]] bool isOnWater() const;
    /// What the vehicle stands on where it is tried out.
    [[nodiscard]] Vehicles::Ground ground() const;
    /// Makes the weather over the lake that of the place where the vehicle is.
    void showWeather();
    /// Draws the lake around `middle` with what `boats` keep out of it. Returns `false` when the device fails.
    bool drawWater(const Junk::Core::Vec3& middle, const Driving::BoatsInWater& boats);
    void enterTrack();
    void leaveTrack();
    void crash(std::string_view kind, float kilometresAnHour);
    void drive(const Junk::Runtime::FrameUpdate& update);
    void applyLights();
    void keepPace(Junk::Runtime::SceneContext& context, const Junk::Runtime::FrameUpdate& update);
    [[nodiscard]] Exhibit exhibit() const;
    void fail(std::string_view reason);

    std::unique_ptr<CreatorPortInterface> m_port;
    std::optional<Junk::Render::QualityTier> m_tier;
    std::unique_ptr<Junk::Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Junk::Render::PostProcessChain> m_postProcess;
    std::unique_ptr<Junk::Render::SceneGraph> m_graph;
    Junk::Render::Entity m_cameraEntity{};
    std::unique_ptr<Vehicles::Showroom> m_showroom;
    std::unique_ptr<Vehicles::VehicleKit> m_kit;
    std::unique_ptr<Vehicles::Vehicle> m_vehicle;
    Water::Lake m_lake;
    /// Made for the first boat.
    std::unique_ptr<Water::WaterSurface> m_water;
    std::unique_ptr<TestTrack> m_track;
    bool m_failed = false;

    Vehicles::VehicleRecipe m_recipe{};
    std::optional<Vehicles::VehicleRecipe> m_shown;
    /// How long the last shape took to build and how long ago that was, in seconds.
    float m_buildSeconds = 0.0f;
    float m_sinceBuild = 0.0f;

    Vehicles::Setting m_place = Vehicles::Setting::STUDIO;
    Vehicles::VehicleLights m_lights{};
    float m_steer = 0.0f;
    /// How much damage vehicles take on the test track.
    float m_damage = 1.0f;
    /// The weather where boats are driven.
    Water::Weather m_weather{};
    float m_sinceReport = 0.0f;
    /// How long the last frame took, in seconds.
    float m_seconds = 0.0f;

    ShowCamera m_camera;
    ClearArea m_area{};
    /// The width of the picture over its height.
    float m_aspect = 1.6f;
    float m_spin = 0.0f;
    PictureKeeper m_picture;
    /// The most error a level of detail may show, in pixels, when no level is asked for.
    float m_screenError = 1.0f;
    std::optional<std::size_t> m_detail;
    /// The level of detail and the number of triangles that the page shows.
    std::optional<std::pair<std::size_t, std::size_t>> m_reportedDetail;
    float m_sinceCool = 0.0f;
    std::optional<Junk::Core::Vec2> m_dragFrom;
    bool m_dragPans = false;
};

}  // namespace MakersDozen::VehicleCreator
