#include "ItemStage.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <numbers>
#include <span>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Creator::AccessoryKind;
using Creator::AttachPoint;
using Creator::ItemPlace;
using Creator::WornSide;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::string_view HOLDS_FILE = "holds.mdca";
constexpr std::string_view MOVES_FILE = "items/moves.mdca";
constexpr std::string_view RESTING_CLIP = "idle";
constexpr std::string_view NOTHING = "none";
/// How high the stands for what characters take off are, in metres.
constexpr float STAND_TOP = 0.800f;
constexpr float STOOL_TOP = 0.580f;
/// Within how many seconds an item is out of the hands that are needed, and back in them.
constexpr float TUCKS = 0.20f;

struct SetItem {
    std::string_view m_name{};
    /// Where it is worn; an item without a point stands on the floor.
    std::optional<AttachPoint> m_point{};
};

/// Something the character wears that a set lets it take off: accessories of any kind from the first to the last.
struct SetAccessory {
    std::string_view m_name{};
    AccessoryKind m_first = AccessoryKind::NONE;
    AccessoryKind m_last = AccessoryKind::NONE;
    WornSide m_side = WornSide::LEFT;
};

}  // namespace

struct ItemSet {
    std::string_view m_name{};
    std::array<SetItem, 2> m_items{};
    std::size_t m_count = 1;
    /// Where what is not worn stands, from the feet of a character with legs of the usual length, in metres.
    Vec3 m_stands{};
    /// How high above the floor there things are set down, and whether they are turned to the character then.
    float m_top = 0.0f;
    bool m_facesCharacter = false;
    std::optional<SetAccessory> m_accessory{};
    /// The clip that holds the last item ready, and what takes it into the hands for that, as events of clips say it.
    std::string_view m_ready{};
    std::string_view m_takes{};
    std::string_view m_reaches{};
};

namespace {

/// Something characters do with the items of a set, as clips over what the legs do.
struct ItemMove {
    std::string_view m_clip{};
    std::string_view m_set{};
    /// What goes on when the move is over, if anything.
    std::string_view m_next{};
    /// Whether it needs the whole body.
    bool m_stands = false;
};

constexpr std::array SETS{
    ItemSet{
        .m_name = "sword",
        .m_items = {{{"scabbard", AttachPoint::LEFT_HIP}, {"sword", AttachPoint::LEFT_HIP}}},
        .m_count = 2,
        .m_ready = "swordHold",
        .m_takes = "right sword"},
    ItemSet{
        .m_name = "pistol",
        .m_items = {{{"holster", AttachPoint::RIGHT_HIP}, {"pistol", AttachPoint::RIGHT_HIP}}},
        .m_count = 2,
        .m_ready = "pistolCarry",
        .m_takes = "right pistol",
        .m_reaches = "left pistol"},
    ItemSet{
        .m_name = "rifle",
        .m_items = {{{"rifle", AttachPoint::BACK}, {}}},
        .m_ready = "rifleCarry",
        .m_takes = "right rifle",
        .m_reaches = "left rifle"},
    ItemSet{.m_name = "crate", .m_items = {{{"crate", std::nullopt}, {}}}, .m_stands = {0.0f, 0.0f, 0.45f}},
    ItemSet{
        .m_name = "left-watch",
        .m_items = {{{"stand", std::nullopt}, {}}},
        .m_stands = {-0.340f, 0.0f, 0.300f},
        .m_top = STAND_TOP,
        .m_accessory = {{"watch", AccessoryKind::ROUND_WATCH, AccessoryKind::SMART_WATCH, WornSide::LEFT}}},
    ItemSet{
        .m_name = "right-watch",
        .m_items = {{{"stand", std::nullopt}, {}}},
        .m_stands = {0.340f, 0.0f, 0.300f},
        .m_top = STAND_TOP,
        .m_accessory = {{"watch", AccessoryKind::ROUND_WATCH, AccessoryKind::SMART_WATCH, WornSide::RIGHT}}},
    ItemSet{
        .m_name = "pack",
        .m_items = {{{"stool", std::nullopt}, {}}},
        .m_stands = {-0.200f, 0.0f, 0.430f},
        .m_top = STOOL_TOP,
        .m_facesCharacter = true,
        .m_accessory = {{"pack", AccessoryKind::BACKPACK, AccessoryKind::BACKPACK, WornSide::LEFT}}},
};

constexpr std::array MOVES{
    ItemMove{"swordPick", "sword", "swordHold"},
    ItemMove{"swordDraw", "sword", "swordHold"},
    ItemMove{"swordSwing", "sword", "swordHold"},
    ItemMove{"swordSheathe", "sword"},
    ItemMove{"pistolPick", "pistol", "pistolCarry"},
    ItemMove{"pistolDraw", "pistol", "pistolCarry"},
    ItemMove{"pistolRaise", "pistol", "pistolAim"},
    ItemMove{"pistolFire", "pistol", "pistolAim"},
    ItemMove{"pistolLower", "pistol", "pistolCarry"},
    ItemMove{"pistolHolster", "pistol"},
    ItemMove{"riflePick", "rifle", "rifleCarry"},
    ItemMove{"rifleTake", "rifle", "rifleCarry"},
    ItemMove{"rifleRaise", "rifle", "rifleAim"},
    ItemMove{"rifleFire", "rifle", "rifleAim"},
    ItemMove{"rifleLower", "rifle", "rifleCarry"},
    ItemMove{"rifleSling", "rifle"},
    ItemMove{"crateLift", "crate", "crateCarry", true},
    ItemMove{"crateDown", "crate", "", true},
    ItemMove{"watchOff", "left-watch", "", true},
    ItemMove{"watchOn", "left-watch", "", true},
    ItemMove{"rightWatchOff", "right-watch", "", true},
    ItemMove{"rightWatchOn", "right-watch", "", true},
    ItemMove{"packOff", "pack", "", true},
    ItemMove{"packOn", "pack", "", true},
};

std::string fileOf(std::string_view item) {
    return "items/" + std::string(item) + ".mdca";
}

const ItemSet* findSet(std::string_view name) {
    const auto found = std::ranges::find(SETS, name, &ItemSet::m_name);
    return found == SETS.end() ? nullptr : &*found;
}

std::span<const SetItem> itemsOf(const ItemSet& set) {
    return std::span(set.m_items).first(set.m_count);
}

/// Where the item `spot` metres from the feet of the character is, for legs of the usual length, in the world.
Transform placed(const Transform& spot, const Creator::Animator& animator, const Creator::CharacterModel& model) {
    const float legs = animator.legScale();
    const float floor = -model.standing().translation.y;
    return compose(
        model.standing(),
        Transform{
            .translation = spot.translation * legs + Vec3{0.0f, floor, 0.0f},
            .rotation = spot.rotation,
            .scale = spot.scale});
}

}  // namespace

ItemStage::ItemStage(
    CreatorPortInterface& port,
    const Surroundings& surroundings,
    const Creator::BodySpace& space,
    Creator::MotionLibrary& motions) :
        m_port(port), m_surroundings(surroundings), m_space(space), m_motions(motions) {
}

bool ItemStage::bring(std::string_view set, Creator::Animator& animator, Creator::CharacterModel& model) {
    if (set != NOTHING && findSet(set) == nullptr) {
        return false;
    }
    if (m_out != nullptr) {
        for (const SetItem& item : itemsOf(*m_out)) {
            m_items->remove(item.m_name);
        }
        if (m_out->m_accessory.has_value()) {
            m_items->remove(m_out->m_accessory->m_name);
            model.setAside(m_taken, m_out->m_accessory->m_side, false);
        }
        animator.stopOver();
        animator.setLooksAround(true);
    }
    m_out = nullptr;
    m_move.clear();
    m_lies.reset();
    m_asked = set == NOTHING ? std::string{} : std::string(set);
    return true;
}

bool ItemStage::layOut(
    std::string_view set,
    const Transform& spot,
    Creator::Animator& animator,
    Creator::CharacterModel& model) {
    if (!bring(set, animator, model)) {
        return false;
    }
    m_lies = spot;
    return true;
}

bool ItemStage::isMoving() const noexcept {
    return !m_move.empty();
}

void ItemStage::tuckAway(Creator::Animator& animator) {
    const SetItem* const held = m_out == nullptr ? nullptr : &itemsOf(*m_out).back();
    const std::optional<Creator::Carrier::ItemId> id = held == nullptr ? std::nullopt : m_items->find(held->m_name);
    if (!id.has_value() || !held->m_point.has_value()) {
        return;
    }
    m_items->carrier().move(*id, ItemPlace::wornAt(*held->m_point), TUCKS);
    m_items->carrier().release(Creator::Hand::LEFT, TUCKS);
    m_items->carrier().release(Creator::Hand::RIGHT, TUCKS);
    animator.stopOver();
    m_move.clear();
}

void ItemStage::takeOut(Creator::Animator& animator) {
    const std::optional<std::size_t> ready = m_out == nullptr ? std::nullopt : m_motions.findClip(m_out->m_ready);
    if (!ready.has_value()) {
        return;
    }
    m_items->carrier().act("take", m_out->m_takes);
    if (!m_out->m_reaches.empty()) {
        m_items->carrier().act("reach", m_out->m_reaches);
    }
    animator.playOver(*ready, true);
}

Creator::CharacterItems* ItemStage::items() const noexcept {
    return m_out == nullptr ? nullptr : m_items.get();
}

bool ItemStage::perform(std::string_view name, Creator::Animator& animator) {
    const auto move = std::ranges::find(MOVES, name, &ItemMove::m_clip);
    if (move == MOVES.end() || m_out == nullptr || move->m_set != m_out->m_name || !m_move.empty()) {
        return false;
    }
    const std::optional<std::size_t> clip = m_motions.findClip(move->m_clip);
    if (!clip.has_value()) {
        return false;
    }
    if (const std::optional<std::size_t> resting = m_motions.findClip(RESTING_CLIP); move->m_stands && resting) {
        animator.play(*resting, true);
    }
    animator.playOver(*clip, false, m_motions.findClip(move->m_next));
    m_move = name;
    m_moveClip = *clip;
    return true;
}

void ItemStage::setGuides(bool areShown) {
    m_showsGuides = areShown;
    if (m_items != nullptr) {
        m_items->setGuides(areShown);
    }
}

bool ItemStage::showsGuides() const noexcept {
    return m_showsGuides;
}

FileState ItemStage::gather(std::span<const std::string> files) {
    FileState state = FileState::READY;
    for (const std::string& name : files) {
        if (std::ranges::find(m_files, name, &decltype(m_files)::value_type::first) != m_files.end()) {
            continue;
        }
        m_port.request(name);
        RequestedFile file = m_port.take(name);
        if (file.m_state == FileState::PENDING) {
            state = FileState::PENDING;
            continue;
        }
        std::unique_ptr<Creator::ArrayFile> arrays =
            file.m_state == FileState::READY ? Creator::ArrayFile::create(std::move(file.m_bytes)) : nullptr;
        if (arrays == nullptr) {
            return FileState::MISSING;
        }
        m_files.emplace_back(name, std::move(arrays));
    }
    return state;
}

bool ItemStage::begin() {
    if (m_items != nullptr) {
        return true;
    }
    const auto arrays = [&](std::string_view name) -> const Creator::ArrayFile& {
        return *std::ranges::find(m_files, name, &decltype(m_files)::value_type::first)->second;
    };
    m_items = Creator::CharacterItems::create(
        m_surroundings.m_renderer,
        m_surroundings.m_library,
        m_surroundings.m_scene,
        m_surroundings.m_tier,
        arrays(HOLDS_FILE),
        m_space);
    const bool isKnown = m_motions.findClip(MOVES.front().m_clip).has_value();
    return m_items != nullptr && (isKnown || m_motions.add(arrays(MOVES_FILE))) && m_items->setGuides(m_showsGuides);
}

void ItemStage::prepare(Creator::Animator& animator, Creator::CharacterModel& model) {
    const ItemSet* const set = findSet(m_asked);
    std::vector<std::string> files;
    if (m_items == nullptr && (set != nullptr || m_showsGuides)) {
        files = {std::string(HOLDS_FILE), std::string(MOVES_FILE)};
    }
    if (set != nullptr) {
        std::ranges::transform(
            itemsOf(*set), std::back_inserter(files), [](const SetItem& item) { return fileOf(item.m_name); });
    }
    if (files.empty()) {
        return;
    }
    const FileState state = gather(files);
    if (state == FileState::PENDING) {
        return;
    }
    const std::string asked = std::exchange(m_asked, {});
    bool isOut = state == FileState::READY && begin();
    if (isOut) {
        setBody(animator, model);
    }
    if (set == nullptr) {
        m_files.clear();
        m_showsGuides = isOut;
        return;
    }
    isOut = isOut && bringOut(*set, animator, model);
    m_files.clear();
    if (!isOut) {
        JUNK_LOG_ERROR(TAG, "itemsFailed: set=", std::string_view(asked));
        m_port.report("itemsFailed", asked);
        return;
    }
    m_out = set;
    m_port.report("itemsReady", asked);
}

bool ItemStage::bringOut(const ItemSet& set, const Creator::Animator& animator, Creator::CharacterModel& model) {
    if (set.m_accessory.has_value() && !takeAccessory(set, model)) {
        return false;
    }
    const float size = set.m_top > 0.0f ? animator.legScale() : 1.0f;
    const Transform stands{.translation = set.m_stands, .scale = {size, size, size}};
    return std::ranges::all_of(itemsOf(set), [&](const SetItem& item) {
        const auto file = std::ranges::find(m_files, fileOf(item.m_name), &decltype(m_files)::value_type::first);
        const std::shared_ptr<const Creator::Item> read =
            file == m_files.end() ? nullptr : Creator::Item::create(std::move(file->second));
        if (read == nullptr) {
            return false;
        }
        const Creator::Grip* const grip = read->holds()->grip(Creator::Hand::RIGHT);
        ItemPlace place = item.m_point.has_value() ? ItemPlace::wornAt(*item.m_point)
                                                   : ItemPlace::standing(placed(stands, animator, model));
        if (m_lies.has_value() && grip != nullptr && &item == &itemsOf(set).back()) {
            const Vec3 beside = rotate(m_lies->rotation, grip->m_place.translation);
            Transform lies = *m_lies;
            lies.translation = lies.translation - Vec3{beside.x, 0.0f, beside.z};
            place = ItemPlace::standing(lies);
        }
        return m_items->add(item.m_name, read, place);
    });
}

bool ItemStage::takeAccessory(const ItemSet& set, Creator::CharacterModel& model) {
    const SetAccessory& wanted = *set.m_accessory;
    for (auto kind = static_cast<std::uint32_t>(wanted.m_first); kind <= static_cast<std::uint32_t>(wanted.m_last);
         ++kind) {
        m_taken = static_cast<AccessoryKind>(kind);
        const Creator::FittedAccessory* const worn = model.wornAccessory(m_taken, wanted.m_side);
        if (worn != nullptr) {
            return m_items->add(wanted.m_name, *worn) && model.setAside(m_taken, wanted.m_side, true);
        }
    }
    return false;
}

void ItemStage::setBody(Creator::Animator& animator, Creator::CharacterModel& model) {
    if (m_items == nullptr) {
        return;
    }
    m_items->setBody(animator, model.body(), model.wornClothes());
    if (m_out == nullptr || !m_out->m_accessory.has_value()) {
        return;
    }
    const AccessoryKind before = m_taken;
    const bool isWorn = takeAccessory(*m_out, model);
    if (before != m_taken || !isWorn) {
        model.setAside(before, m_out->m_accessory->m_side, false);
    }
    if (!isWorn) {
        const std::string gone(m_out->m_name);
        bring(NOTHING, animator, model);
        m_port.report("itemsGone", gone);
    }
}

void ItemStage::advance(Creator::Animator& animator, const Creator::CharacterModel& model, float seconds) {
    if (m_items == nullptr) {
        animator.advance(seconds);
        return;
    }
    if (m_out != nullptr) {
        const Vec3 upward{0.0f, 1.0f, 0.0f};
        const float turn = m_out->m_facesCharacter ? std::numbers::pi_v<float> : 0.0f;
        const Transform spot{
            .translation = m_out->m_stands + Vec3{0.0f, m_out->m_top, 0.0f},
            .rotation = Junk::Core::Quat::fromAxisAngle(upward, turn)};
        m_items->carrier().setSpot(placed(spot, animator, model));
    }
    m_items->advance(animator, seconds, model.standing());
    if (!m_move.empty() && animator.clipOver() != m_moveClip) {
        m_port.report("performed", std::exchange(m_move, {}));
    }
}

}  // namespace MakersDozen::CharacterCreator
