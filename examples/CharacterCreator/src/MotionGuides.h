#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "CreatorPortInterface.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/HoldGuides.h"

namespace MakersDozen::CharacterCreator {

/// Shows developers what moves the character of the test ground, and where its hands and feet touch something.
class MotionGuides final {
public:
    /// What the marks appear in. All of it must outlive them.
    struct Surroundings {
        Junk::Render::ForwardRenderer& m_renderer;
        const Junk::Render::MaterialShaderLibrary& m_shaders;
        Junk::Render::SceneGraph& m_scene;
        CreatorPortInterface& m_port;
    };

    explicit MotionGuides(const Surroundings& surroundings);

    /// Shows the guides or takes them away.
    void show(bool areShown);
    /// Marks where the character that `animator` moves touches something, and tells that `playing` moves it.
    void update(const Creator::Animator& animator, std::string_view playing);

private:
    Surroundings m_surroundings;
    std::unique_ptr<Creator::HoldGuides> m_marks;
    std::string m_reported;
};

}  // namespace MakersDozen::CharacterCreator
