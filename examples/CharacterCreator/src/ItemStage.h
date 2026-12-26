#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorPortInterface.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterItems.h"
#include "MakersDozen/Creator/CharacterModel.h"
#include "MakersDozen/Creator/Motion.h"

namespace MakersDozen::CharacterCreator {

/// Shows characters with things to hold: brings a set of items out, and plays what characters do with them.
///
/// Nothing of it is read before the first set is brought out. It reports `itemsReady <set>` once a set can be used and
/// `itemsFailed <set>` when a file of it is missing.
class ItemStage final {
public:
    /// What items appear with: what draws them, and for a device of which tier.
    struct Surroundings {
        Junk::Render::ForwardRenderer& m_renderer;
        const Junk::Render::MaterialShaderLibrary& m_library;
        Junk::Render::SceneGraph& m_scene;
        Junk::Render::QualityTier m_tier;
    };

    /// All that is given must outlive it.
    ItemStage(
        CreatorPortInterface& port,
        const Surroundings& surroundings,
        const Creator::BodySpace& space,
        Creator::MotionLibrary& motions);

    /// Puts away what is out and brings out the items of `set`, or nothing for `none`. Returns `false` when there is no
    /// such set.
    bool bring(std::string_view set, Creator::Animator& animator);

    /// Plays the move `name` with the items, and reports `performed <move>` when it is over. Returns `false` when the
    /// set that is out has no such move, or another move is not over yet.
    bool perform(std::string_view name, Creator::Animator& animator);

    /// Shows where the character carries and holds things, with or without a set, or hides it.
    void setGuides(bool areShown);

    /// Reads what has come of the set that is asked for, and brings it out.
    void prepare(Creator::Animator& animator, const Creator::CharacterModel& model);

    /// Lays the items on the character as it is now.
    void setBody(const Creator::Animator& animator, const Creator::CharacterModel& model);

    /// Moves `animator`, and the items with it, on by `seconds`.
    void advance(Creator::Animator& animator, const Creator::CharacterModel& model, float seconds);

private:
    /// Whether all of `files` have come; those that have are kept.
    [[nodiscard]] FileState gather(std::span<const std::string> files);
    [[nodiscard]] bool begin();
    /// Where something stands on the floor in reach of the character.
    [[nodiscard]] static Junk::Core::Transform inFront(
        const Creator::Animator& animator,
        const Creator::CharacterModel& model);

    CreatorPortInterface& m_port;
    Surroundings m_surroundings;
    const Creator::BodySpace& m_space;
    Creator::MotionLibrary& m_motions;
    std::unique_ptr<Creator::CharacterItems> m_items;
    std::vector<std::pair<std::string, std::unique_ptr<Creator::ArrayFile>>> m_files;
    std::string m_asked;
    std::string m_out;
    bool m_showsGuides = false;
    /// The move that is not over yet, and its clip.
    std::string m_move;
    std::size_t m_moveClip = 0;
};

}  // namespace MakersDozen::CharacterCreator
