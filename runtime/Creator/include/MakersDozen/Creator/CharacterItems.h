#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/Carrier.h"
#include "MakersDozen/Creator/HoldGuides.h"
#include "MakersDozen/Creator/Item.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/ItemModelInterface.h"

namespace MakersDozen::Creator {

/// The items a character holds, wears or uses, and what is seen of them. The clips it plays tell what happens to them.
///
/// Besides the events of `Carrier::act`, `open <item>` and `close <item>` bring an item to its open shape and back, and
/// `open left <item>` takes the loop of a strap off the left arm, which `close left <item>` puts it back on. The
/// payload may end with the seconds that takes.
class CharacterItems final {
public:
    /// Lets items appear in `scene`, which `renderer` draws, for a device of `tier`; both and `library` must outlive
    /// it. `holds` are the arrays of `holds.mdca`. Returns `nullptr`, after logging the reason, when they are
    /// incomplete.
    [[nodiscard]] static std::unique_ptr<CharacterItems> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        Junk::Render::QualityTier tier,
        const ArrayFile& holds,
        const BodySpace& space);

    ~CharacterItems();
    CharacterItems(const CharacterItems&) = delete;
    CharacterItems& operator=(const CharacterItems&) = delete;

    /// Lets the item in `file`, which `creator_kit.py item` wrote, appear at `place` under `name`, in place of the one
    /// that has the name already. Returns `false`, after logging the reason, when the file or the device fails.
    bool add(std::string_view name, std::unique_ptr<ArrayFile> file, const ItemPlace& place);
    bool add(std::string_view name, std::shared_ptr<const Item> item, const ItemPlace& place);

    /// Lets `accessory`, which was fitted to the body of the last `setBody`, be the item `name`, worn where it is. One
    /// that has the name already takes the looks and the fit of `accessory`, but stays where it is and as open as it
    /// is. Returns `false`, after logging the reason, when it stays on or the device fails.
    bool add(std::string_view name, const FittedAccessory& accessory);
    void remove(std::string_view name);

    [[nodiscard]] std::optional<Carrier::ItemId> find(std::string_view name) const noexcept;
    /// Where the place `mark` of the item is, such as the muzzle of a rifle, or without one the item itself, in the
    /// world. Empty when the item or the mark is not there.
    [[nodiscard]] std::optional<Junk::Core::Transform> whereIs(std::string_view name, std::string_view mark = {}) const;
    /// Has the character turn its back until the place `mark` of the item, which points along +Z, points at `at` in the
    /// world, `share` of the way from 0 to 1, until it is told something else. The feet go on with what they do.
    void aim(std::string_view name, std::string_view mark, const Junk::Core::Vec3& at, float share);

    /// Multiplies the colours of the item by `tint`, such as to show players what they can pick up.
    void setTint(std::string_view name, const Junk::Core::Vec3& tint);

    /// Opens the item to `share`, from 0 to 1, within `seconds`.
    void setOpen(std::string_view name, float share, float seconds, Opening opening = Opening::WHOLE);

    /// Lays the items on the body and clothes of `animator`.
    void setBody(const Animator& animator, const BodyShape& body, std::span<const WornCloth> clothes);

    /// Moves `animator` on by `seconds`, with its hands on what it holds, for a character that stands at `standing` in
    /// the world, and the items along with it.
    void advance(Animator& animator, float seconds, const Junk::Core::Transform& standing);

    [[nodiscard]] Carrier& carrier() noexcept;

    /// Shows developers the attachment points of the body, the grips of all items, and where an item changes hands at
    /// the moment it does, or hides them. Returns `false`, after logging the reason, when the device fails.
    bool setGuides(bool areShown);

private:
    struct Shown {
        std::string m_name;
        Carrier::ItemId m_id = 0;
        std::unique_ptr<ItemModelInterface> m_model;
        std::shared_ptr<const ItemHolds> m_holds{};
        /// Places all over it that the arms make room for when it hangs on the body.
        std::vector<Junk::Core::Vec3> m_outline{};
        OpenShares m_open{};
        OpenShares m_opensTo{};
        /// How much of the way from closed to open it makes in a second.
        OpenShares m_opens{};
        /// How far it has settled on the body.
        float m_worn = 0.0f;
        /// Where on the body the arms have made room for it.
        std::vector<AttachPoint> m_rooms{};
    };

    CharacterItems(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        Junk::Render::QualityTier tier);

    [[nodiscard]] Shown* shown(std::string_view name) noexcept;
    void act(std::string_view event, std::string_view payload);
    /// How the body of a character that stands at `standing` has to turn to aim.
    [[nodiscard]] Aim aimFrom(const Junk::Core::Transform& standing) const;
    void open(std::string_view payload, float share);
    /// Moves what opens, closes or settles on by `seconds` and shows it.
    void showAt(Shown& shown, const Animator& animator, float seconds, const Junk::Core::Transform& standing) const;
    /// Has the arms of `animator` make room for the items that hang where none has hung before.
    void makeRoom(Animator& animator);
    /// Shows the guides for the pose that `animator` is in, of a character that stands at `standing`.
    void guide(const Animator& animator, const Junk::Core::Transform& standing, float seconds);

    Junk::Render::ForwardRenderer& m_renderer;
    const Junk::Render::MaterialShaderLibrary& m_library;
    Junk::Render::SceneGraph& m_scene;
    Junk::Render::QualityTier m_tier;
    std::unique_ptr<Carrier> m_carrier;
    std::vector<Shown> m_shown;
    /// The joints of the shoulder, elbow and wrist of each arm, left first.
    std::array<std::array<std::size_t, 3>, 2> m_arms{};
    /// The joints of the body at rest.
    std::vector<Junk::Core::Transform> m_rest;
    std::unique_ptr<HoldGuides> m_guides;
    /// What is aimed with, and at what in the world.
    std::string m_aimsWith;
    std::string m_aimsAlong;
    Junk::Core::Vec3 m_aimsAt{};
    float m_aims = 0.0f;
    /// The item that changed hands last, and for how long that is still shown.
    Carrier::ItemId m_handedOver = 0;
    float m_handoverSeconds = 0.0f;
};

}  // namespace MakersDozen::Creator
