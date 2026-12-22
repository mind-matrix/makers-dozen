#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "CreatorCharacter.h"
#include "CreatorChoices.h"
#include "CreatorOptions.h"
#include "Junk/Assets/AssetSourceInterface.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Platform/Event.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/PackScene.h"
#include "Junk/Runtime/Application.h"
#include "Junk/Runtime/Frame.h"
#include "Junk/Runtime/LoadProgress.h"
#include "Junk/Runtime/SceneContext.h"
#include "Junk/Runtime/SceneInterface.h"
#include "Junk/Ui2d/Layer.h"
#include "Junk/Ui2d/WidgetTree.h"
#include "TurntableCamera.h"

namespace MakersDozen::CharacterCreator {

/// A character creator on a phone, a Raspberry Pi or a desktop: a MakersDozen character turning on a turntable beside a
/// panel that reshapes its body with sliders, picks its skin tint, outfit and hair style, and picks the clip it plays.
///
/// Every mix of skin tint, outfit and hair style is a pack of its own, as md builds a character spec's creator section;
/// picking one reads that pack and swaps the character for it, keeping the body shape, the clip and the camera. The
/// panel keeps a place for describing a move in words, which waits for MakersDozen's text-to-motion model.
class CreatorScene final : public Junk::Runtime::SceneInterface {
public:
    /// Reads the options (see `parseCreatorOptions`) and adds the CPU programs of the shaders it draws with. Returns
    /// `nullptr`, after printing the usage, for options it does not understand.
    [[nodiscard]] static std::unique_ptr<CreatorScene> create(Junk::Runtime::MainSceneSetup& setup);

    void onLoad(Junk::Runtime::SceneContext& context) override;
    [[nodiscard]] Junk::Runtime::LoadProgress onLoadUpdate(Junk::Runtime::SceneContext& context) override;
    void onEnter(Junk::Runtime::SceneContext& context) override;
    void onUpdate(Junk::Runtime::SceneContext& context, const Junk::Runtime::FrameUpdate& update) override;
    void onRender(Junk::Runtime::SceneContext& context, const Junk::Runtime::RenderFrame& frame) override;
    void onExit(Junk::Runtime::SceneContext& context) override;
    void onUnload(Junk::Runtime::SceneContext& context) override;

private:
    struct Slider {
        std::string m_parameter{};
        Junk::Ui2d::WidgetId m_caption{};
        Junk::Ui2d::WidgetId m_bar{};
    };
    struct Drag {
        std::size_t m_slider = 0;
        std::optional<std::uint64_t> m_touch{};
    };
    struct Pointer {
        std::uint64_t m_touch = 0;
        Junk::Core::Vec2 m_at{};
        Junk::Core::Vec2 m_from{};
    };

    struct MouseDrag {
        Junk::Core::Vec2 m_at{};
        bool m_pans = false;
        bool m_moved = false;
    };

    struct Tap {
        Junk::Core::Vec2 m_at{};
        float m_seconds = 0.0f;
    };
    struct Column {
        float m_x = 0.0f;
        float m_y = 0.0f;
        float m_width = 0.0f;
    };

    explicit CreatorScene(CreatorOptions options);

    void readPack(const std::string& path);
    void onFontRead(Junk::Assets::AssetReadResult result);
    void onCharacterRead(Junk::Assets::AssetReadResult result);
    void onStudioRead(Junk::Assets::AssetReadResult result);
    void turnStudio();
    void placeCharacter(std::unique_ptr<CreatorCharacter> character);
    void applyStartOptions();
    void pickVariant(const Character::CreatorPick& pick);
    void pickClip(const std::string& clip);
    void setShapeValue(std::size_t slider, float value);

    void buildWidgets(bool portrait);
    void addHeader(Junk::Ui2d::WidgetTree& tree, Column& column, const std::string& text) const;
    void addSlider(Junk::Ui2d::WidgetTree& tree, Column& column, std::size_t parameter);
    [[nodiscard]] std::vector<Junk::Ui2d::WidgetId> addChoices(
        Junk::Ui2d::WidgetTree& tree,
        Column& column,
        std::span<const std::string> labels,
        const std::function<void(std::size_t)>& onPick);
    void refreshWidgets();

    void handleSliderDrags(std::span<const Junk::Platform::Event> events);
    void handleTurntable(std::span<const Junk::Platform::Event> events, float pictureHeight, float seconds);

    CreatorOptions m_options;
    Junk::Runtime::SceneContext* m_context = nullptr;
    std::unique_ptr<Junk::Assets::AssetSourceInterface> m_source;
    std::unique_ptr<Junk::Render::MaterialShaderLibrary> m_library;
    std::unique_ptr<Junk::Render::ForwardRenderer> m_renderer;
    std::unique_ptr<Junk::Ui2d::Layer> m_layer;
    std::unique_ptr<Junk::Ui2d::WidgetTree> m_widgets;
    std::unique_ptr<CreatorCharacter> m_character;
    std::shared_ptr<std::optional<Junk::Assets::AssetReadResult>> m_fontRead;
    std::shared_ptr<std::optional<Junk::Assets::AssetReadResult>> m_characterRead;
    std::shared_ptr<std::optional<Junk::Assets::AssetReadResult>> m_studioRead;
    std::unique_ptr<Junk::Render::PackScene> m_studio;
    float m_studioYaw = 0.0f;
    std::string m_readingPath{};
    CreatorChoices m_choices{};
    CreatorChoices m_shown{};
    TurntableCamera m_camera{};
    Junk::Ui2d::FontId m_font{};
    Junk::Ui2d::WidgetId m_panel{};
    Junk::Ui2d::WidgetId m_status{};
    std::vector<Slider> m_sliders{};
    std::vector<Junk::Ui2d::WidgetId> m_skinTintButtons{};
    std::vector<Junk::Ui2d::WidgetId> m_outfitButtons{};
    std::vector<Junk::Ui2d::WidgetId> m_hairStyleButtons{};
    std::vector<Junk::Ui2d::WidgetId> m_clipButtons{};
    std::optional<Drag> m_drag{};
    std::vector<Pointer> m_pointers{};
    std::optional<MouseDrag> m_mouse{};
    Junk::Core::Vec2 m_hover{};
    std::optional<Tap> m_lastTap{};
    bool m_pinched = false;
    float m_seconds = 0.0f;
    std::optional<bool> m_portrait{};
    Junk::Core::Vec2 m_picture{};
    std::uint64_t m_frameCount = 0;
    bool m_fontPending = false;
    bool m_failed = false;
};

}  // namespace MakersDozen::CharacterCreator
