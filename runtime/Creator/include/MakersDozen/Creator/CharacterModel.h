#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// The shaders `CharacterModel` and the studio draw with, for `Junk::Render::MaterialShaderLibrary`.
[[nodiscard]] std::vector<Junk::Render::MaterialShaderSource> shaderSources();

/// How much of a character is drawn.
struct ModelDetail {
    /// The share of the strands of hair that are drawn, thicker the fewer there are.
    float m_hair = 1.0f;
    /// How many pixels one metre covers one metre away.
    float m_pixelsPerMetre = 1000.0f;
    /// How far the viewer is, in metres. Coarser meshes and fewer strands are drawn from afar.
    float m_distance = 2.0f;
};

/// How long the parts of building a character took, in milliseconds.
struct ModelTimings {
    float m_body = 0.0f;
    float m_skin = 0.0f;
    float m_hair = 0.0f;
};

/// A character in a scene: builds the body, skin, eyes, hair and clothes a recipe asks for and moves them.
class CharacterModel final {
public:
    /// Prepares characters from `body`, the arrays of `body.mdca`. `renderer`, `library`, `scene` and `space`, which
    /// must be made from `body`, must outlive the model. Returns `nullptr`, after logging the reason, when the data or
    /// the device fails.
    [[nodiscard]] static std::unique_ptr<CharacterModel> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        const ArrayFile& body,
        const BodySpace& space);

    ~CharacterModel();
    CharacterModel(const CharacterModel&) = delete;
    CharacterModel& operator=(const CharacterModel&) = delete;

    /// The files, relative to `data/creator`, that showing `recipe` needs and `addFile` was not given.
    [[nodiscard]] std::vector<std::string> missingFiles(const CharacterRecipe& recipe) const;

    /// Takes the file `name`. Returns `false`, after logging the reason, when it cannot be read.
    bool addFile(std::string_view name, std::vector<std::byte> bytes);

    /// Shows `recipe`, building the parts that differ from the recipe shown before. What takes longer follows in the
    /// next calls to `refine`: the hair of the head after a change of body, and the beard as well when clothes or other
    /// hair change with the body. Precondition: `missingFiles(recipe)` is empty. Returns `false`, after logging the
    /// reason, when the device fails.
    bool show(const CharacterRecipe& recipe);

    /// Builds one part that `show` left for later. Returns whether another is left.
    bool refine();

    void setDetail(const ModelDetail& detail);

    /// Moves the character as `animator` poses it, `seconds` after the last time.
    void pose(const Animator& animator, float seconds);

    /// The body shown.
    [[nodiscard]] const BodyShape& body() const noexcept;
    /// What it wears that its arms can touch, from the skin outwards. Valid until the next call to `show`.
    [[nodiscard]] std::span<const WornCloth> wornClothes() const noexcept;

    /// What the character stands on: its bare feet or its shoes.
    [[nodiscard]] const Soles& soles() const noexcept;
    [[nodiscard]] const ModelTimings& timings() const noexcept;
    /// How many triangles are drawn.
    [[nodiscard]] std::size_t triangleCount() const noexcept;

private:
    struct State;

    explicit CharacterModel(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Creator
