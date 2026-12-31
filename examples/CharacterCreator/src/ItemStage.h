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

struct ItemSet;

/// Shows characters with things to hold: brings a set of items out, and plays what characters do with them. Some sets
/// are what the character wears already, such as `left-watch`, with something to set it down on.
///
/// Nothing of it is read before the first set is brought out. It reports `itemsReady <set>` once a set can be used,
/// `itemsFailed <set>` when a file of it is missing or it is not worn, and `itemsGone <set>` when the character does
/// not wear it any more.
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
    bool bring(std::string_view set, Creator::Animator& animator, Creator::CharacterModel& model);

    /// The like, but with the item of `set` that is held lying in the world: its grip for the right hand is over
    /// `spot`, and it is turned like that. It is worn where it always is once it has been put away.
    bool layOut(
        std::string_view set,
        const Junk::Core::Transform& spot,
        Creator::Animator& animator,
        Creator::CharacterModel& model);

    /// Plays the move `name` with the items, and reports `performed <move>` when it is over. Returns `false` when the
    /// set that is out has no such move, or another move is not over yet.
    bool perform(std::string_view name, Creator::Animator& animator);

    /// Whether a move is not over yet.
    [[nodiscard]] bool isMoving() const noexcept;

    /// Puts what the hands hold where it is worn, or back into them, without a move and within a moment: for when the
    /// character needs its hands.
    void tuckAway(Creator::Animator& animator);
    void takeOut(Creator::Animator& animator);

    /// The items themselves while a set is out, or null.
    [[nodiscard]] Creator::CharacterItems* items() const noexcept;

    /// Shows where the character carries and holds things, with or without a set, or hides it.
    void setGuides(bool areShown);
    [[nodiscard]] bool showsGuides() const noexcept;

    /// Reads what has come of the set that is asked for, and brings it out.
    void prepare(Creator::Animator& animator, Creator::CharacterModel& model);

    /// Lays the items on the character as it is now.
    void setBody(Creator::Animator& animator, Creator::CharacterModel& model);

    /// Moves `animator`, and the items with it, on by `seconds`.
    void advance(Creator::Animator& animator, const Creator::CharacterModel& model, float seconds);

private:
    /// Whether all of `files` have come; those that have are kept.
    [[nodiscard]] FileState gather(std::span<const std::string> files);
    [[nodiscard]] bool begin();
    /// Brings out what `set` tells; its files are read.
    [[nodiscard]] bool bringOut(const ItemSet& set, const Creator::Animator& animator, Creator::CharacterModel& model);
    /// Lets the accessory of `set`, as the character wears it now, be an item. Returns `false` when it wears none.
    [[nodiscard]] bool takeAccessory(const ItemSet& set, Creator::CharacterModel& model);

    CreatorPortInterface& m_port;
    Surroundings m_surroundings;
    const Creator::BodySpace& m_space;
    Creator::MotionLibrary& m_motions;
    std::unique_ptr<Creator::CharacterItems> m_items;
    std::vector<std::pair<std::string, std::unique_ptr<Creator::ArrayFile>>> m_files;
    std::string m_asked;
    /// Where the item of `m_asked` that is held lies, unless it is worn.
    std::optional<Junk::Core::Transform> m_lies{};
    const ItemSet* m_out = nullptr;
    /// The accessory that is an item now.
    Creator::AccessoryKind m_taken = Creator::AccessoryKind::NONE;
    bool m_showsGuides = false;
    /// The move that is not over yet, and its clip.
    std::string m_move;
    std::size_t m_moveClip = 0;
};

}  // namespace MakersDozen::CharacterCreator
