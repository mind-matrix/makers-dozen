#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterParts.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/SharedTextures.h"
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

/// What a character may take of the device it is drawn on, chosen once for good.
struct ModelQuality {
    /// Whether skin, cloth and hair are drawn with the lean shaders, which leave out what shows least.
    bool m_isLean = false;
    /// The sides of the textures that the colours of the body's skin and designed clothes are painted into, in texels.
    /// The pictures that the skin is painted from are no higher either.
    std::uint32_t m_skinTexels = 2048;
    /// Those of the colours and the relief of the head, and of the relief of the body.
    std::uint32_t m_headTexels = 2048;
    std::uint32_t m_reliefTexels = 1024;
    std::uint32_t m_clothTexels = 1024;
    /// How high the pictures that clothes are made from are at most.
    std::uint32_t m_pictureTexels = 1024;
    /// How many garments stay loaded, in case they are worn again. What is worn stays loaded in any case.
    std::size_t m_garments = 9;
    std::uint16_t m_anisotropy = 8;
};

/// The quality for a device of `tier`.
[[nodiscard]] ModelQuality modelQuality(Junk::Render::QualityTier tier) noexcept;

/// The bytes of pictures by the names of their files.
using PictureFiles = std::map<std::string, std::vector<std::byte>>;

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
    /// must be made from `body`, must outlive the model. Models of the same `quality` can share `textures`. Returns
    /// `nullptr`, after logging the reason, when the data or the device fails.
    [[nodiscard]] static std::unique_ptr<CharacterModel> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        const ArrayFile& body,
        const BodySpace& space,
        const ModelQuality& quality = {},
        std::shared_ptr<SharedTextures> textures = nullptr);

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

    /// About how much work it is for the graphics processor to draw the character as `detail` says into a picture of
    /// `picture` pixels, for comparing one detail with another.
    [[nodiscard]] float work(const ModelDetail& detail, float picture) const noexcept;

    /// Puts the character at `place` from the next `pose` on.
    void setPlace(const CharacterPlace& place) noexcept;

    /// What takes the space of the character, which its body and its `Animator` are measured in, to the world.
    [[nodiscard]] Junk::Core::Transform standing() const;

    /// Moves the character as `animator` poses it, `seconds` after the last time.
    void pose(const Animator& animator, float seconds);

    /// What the character shown consists of, with its hair combed anew in full detail, and with textures in the full
    /// resolution of the pictures they are made from: `files` holds those that `reducedFiles` names. Precondition:
    /// `show` has succeeded, and `refine` has nothing left to do.
    [[nodiscard]] CharacterParts parts(PictureFiles files) const;

    /// The names of the pictures that the character shown has in a lower resolution than their files.
    [[nodiscard]] std::vector<std::string> reducedFiles() const;

    /// The body shown.
    [[nodiscard]] const BodyShape& body() const noexcept;
    /// What it wears that its arms can touch, from the skin outwards. Valid until the next call to `show`.
    [[nodiscard]] std::span<const WornCloth> wornClothes() const noexcept;

    /// The accessory `kind` as it is worn on `side`, or `nullptr`. Valid until the next call to `show` or `refine`.
    [[nodiscard]] const FittedAccessory* wornAccessory(AccessoryKind kind, WornSide side) const noexcept;

    /// Does not draw the accessory `kind` that is worn on `side`, which the character is dressed for as before, while
    /// `isAside`. Returns `false`, after logging the reason, when the device fails.
    bool setAside(AccessoryKind kind, WornSide side, bool isAside);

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
