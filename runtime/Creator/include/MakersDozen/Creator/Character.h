#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterItems.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/SharedTextures.h"

namespace MakersDozen::Creator {

/// Reads the file of a name relative to `data/creator`; nothing when it cannot be read.
using FileReader = std::function<std::optional<std::vector<std::byte>>(std::string_view name)>;

/// Reads files from `directory`.
[[nodiscard]] FileReader readerOf(std::filesystem::path directory);

class CharacterKit;

/// A character in a game: its look and how it moves.
class Character final {
public:
    /// Shows `recipe` from now on. Returns `false`, after logging the reason, when a file or the device fails.
    bool show(const CharacterRecipe& recipe);

    /// Fades to the motion `name` and repeats it. Returns `false`, after logging the reason, when there is none.
    bool play(std::string_view name);

    /// Fades to the motion `name`, and back when it ends. Returns `false`, after logging the reason, when there is
    /// none.
    bool playOnce(std::string_view name);

    /// Fades to the motion `name` over what `play` plays, of which only what `name` does not move is still seen, such
    /// as the legs. Returns `false`, after logging the reason, when there is none.
    bool playOver(std::string_view name);

    /// As `playOver`, but when the motion ends goes on with `next`, or leaves the body to what `play` plays when that
    /// is empty.
    bool playOnceOver(std::string_view name, std::string_view next = {});

    /// Ends what `playOver` and `playOnceOver` play.
    void stopOver();

    /// Reads the item `items/<name>.mdca`, which `creator_kit.py item` wrote, and has it appear at `place`, where the
    /// events of motions call it `name`. Returns `false`, after logging the reason, when the file or the device fails.
    bool carry(std::string_view name, const ItemPlace& place);

    /// Lets the hands take off the accessory `kind` that the character wears on `side`, and put it on again: it is the
    /// item `name` from now on, worn where it is, until `fasten` or the next `show`. Returns `false`, after logging the
    /// reason, when it is not worn, stays on, or the device fails.
    bool unfasten(std::string_view name, AccessoryKind kind, WornSide side = WornSide::LEFT);

    /// Has the character wear the accessory that is the item `name` as it did before, wherever that is.
    void fasten(std::string_view name);

    /// Moves the character on by `seconds` to `place`, where the camera is at `viewer`, in the world. `pixelsPerMetre`
    /// is how many pixels of the picture one metre covers one metre away, which chooses the level of detail.
    void update(float seconds, const CharacterPlace& place, const Junk::Core::Vec3& viewer, float pixelsPerMetre);

    /// What the character holds, wears or uses.
    [[nodiscard]] CharacterItems& items() noexcept;
    [[nodiscard]] Animator& animator() noexcept;
    [[nodiscard]] CharacterModel& model() noexcept;

private:
    friend class CharacterKit;

    struct Unfastened {
        std::string m_name;
        AccessoryKind m_kind = AccessoryKind::NONE;
        WornSide m_side = WornSide::LEFT;
    };

    Character(
        CharacterKit& kit,
        std::unique_ptr<CharacterModel> model,
        std::unique_ptr<Animator> animator,
        std::unique_ptr<CharacterItems> items);

    /// Has the character wear `accessory` as before.
    void fasten(const Unfastened& accessory);

    /// The motion `name`, or nothing after logging that there is none.
    [[nodiscard]] std::optional<std::size_t> find(std::string_view name) const;

    CharacterKit& m_kit;
    std::unique_ptr<CharacterModel> m_model;
    std::unique_ptr<Animator> m_animator;
    std::unique_ptr<CharacterItems> m_items;
    /// The accessories that are items.
    std::vector<Unfastened> m_unfastened;
    bool m_refines = false;
};

/// What the characters of a game share: the body they are made from, their motions and their files.
class CharacterKit final {
public:
    /// Prepares characters that `renderer` draws in `scene`, from the files that `files` reads, for a device of `tier`.
    /// `renderer` and `scene` must outlive the kit. Returns `nullptr`, after logging the reason, when a file fails.
    [[nodiscard]] static std::unique_ptr<CharacterKit> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        FileReader files,
        Junk::Render::QualityTier tier);

    CharacterKit(const CharacterKit&) = delete;
    CharacterKit& operator=(const CharacterKit&) = delete;

    /// Adds the motions of the file `name`, which `creator_kit.py motion` wrote. Returns `false`, after logging the
    /// reason, when the file fails or a motion has the name of another.
    bool addMotions(std::string_view name);

    /// Makes a character that looks like `recipe`; the kit must outlive it. Returns `nullptr`, after logging the
    /// reason, when a file or the device fails.
    [[nodiscard]] std::unique_ptr<Character> character(const CharacterRecipe& recipe);

    [[nodiscard]] const MotionLibrary& motions() const noexcept;
    /// The joints and muscles of every body, which motion is read for.
    [[nodiscard]] const BodySpace& space() const noexcept;
    [[nodiscard]] const Junk::Render::MaterialShaderLibrary& shaders() const noexcept;

private:
    friend class Character;

    CharacterKit(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        FileReader files,
        Junk::Render::QualityTier tier);

    /// The arrays of the file `name`; `nullptr`, after logging the reason, when it cannot be read.
    [[nodiscard]] std::unique_ptr<ArrayFile> arrays(std::string_view name) const;
    /// Gives `model` the files it lacks for `recipe`.
    [[nodiscard]] bool supply(CharacterModel& model, const CharacterRecipe& recipe) const;

    Junk::Render::ForwardRenderer& m_renderer;
    Junk::Render::SceneGraph& m_scene;
    FileReader m_files;
    Junk::Render::QualityTier m_tier;
    std::unique_ptr<Junk::Render::MaterialShaderLibrary> m_shaders;
    std::unique_ptr<ArrayFile> m_body;
    std::unique_ptr<ArrayFile> m_holds;
    std::unique_ptr<BodySpace> m_space;
    std::unique_ptr<MotionLibrary> m_motions;
    std::shared_ptr<SharedTextures> m_textures = std::make_shared<SharedTextures>();
};

}  // namespace MakersDozen::Creator
