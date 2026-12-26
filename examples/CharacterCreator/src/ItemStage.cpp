#include "ItemStage.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <span>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::CharacterCreator {
namespace {

using Creator::AttachPoint;
using Creator::ItemPlace;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::string_view HOLDS_FILE = "holds.mdca";
constexpr std::string_view MOVES_FILE = "items/moves.mdca";
constexpr std::string_view RESTING_CLIP = "idle";
constexpr std::string_view NOTHING = "none";
/// How far in front of the character clips expect what stands on the floor, in metres, for legs of the usual length.
constexpr float AHEAD = 0.40f;

struct SetItem {
    std::string_view m_name{};
    /// Where it is worn; an item without a point stands on the floor in front of the character.
    std::optional<AttachPoint> m_point{};
};

struct ItemSet {
    std::string_view m_name{};
    std::array<SetItem, 2> m_items{};
    std::size_t m_count = 1;
};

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
    ItemSet{"sword", {{{"scabbard", AttachPoint::LEFT_HIP}, {"sword", AttachPoint::LEFT_HIP}}}, 2},
    ItemSet{"rifle", {{{"rifle", AttachPoint::BACK}, {}}}, 1},
    ItemSet{"crate", {{{"crate", std::nullopt}, {}}}, 1},
};

constexpr std::array MOVES{
    ItemMove{"swordDraw", "sword", "swordHold"},
    ItemMove{"swordSwing", "sword", "swordHold"},
    ItemMove{"swordSheathe", "sword"},
    ItemMove{"rifleTake", "rifle", "rifleCarry"},
    ItemMove{"rifleRaise", "rifle", "rifleAim"},
    ItemMove{"rifleFire", "rifle", "rifleAim"},
    ItemMove{"rifleLower", "rifle", "rifleCarry"},
    ItemMove{"rifleSling", "rifle"},
    ItemMove{"crateLift", "crate", "crateCarry", true},
    ItemMove{"crateDown", "crate", "", true},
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

}  // namespace

ItemStage::ItemStage(
    CreatorPortInterface& port,
    const Surroundings& surroundings,
    const Creator::BodySpace& space,
    Creator::MotionLibrary& motions) :
        m_port(port), m_surroundings(surroundings), m_space(space), m_motions(motions) {
}

bool ItemStage::bring(std::string_view set, Creator::Animator& animator) {
    if (set != NOTHING && findSet(set) == nullptr) {
        return false;
    }
    if (const ItemSet* const before = findSet(m_out); before != nullptr) {
        for (const SetItem& item : itemsOf(*before)) {
            m_items->remove(item.m_name);
        }
        animator.stopOver();
        animator.setLooksAround(true);
    }
    m_out.clear();
    m_move.clear();
    m_asked = set == NOTHING ? std::string{} : std::string(set);
    return true;
}

bool ItemStage::perform(std::string_view name, Creator::Animator& animator) {
    const auto move = std::ranges::find(MOVES, name, &ItemMove::m_clip);
    if (move == MOVES.end() || move->m_set != m_out || !m_move.empty()) {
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
    return m_items != nullptr && m_motions.add(arrays(MOVES_FILE)) && m_items->setGuides(m_showsGuides);
}

void ItemStage::prepare(Creator::Animator& animator, const Creator::CharacterModel& model) {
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
    for (const SetItem& item : itemsOf(*set)) {
        const auto file = std::ranges::find(m_files, fileOf(item.m_name), &decltype(m_files)::value_type::first);
        isOut = isOut && file != m_files.end() &&
                m_items->add(
                    item.m_name,
                    std::move(file->second),
                    item.m_point.has_value() ? ItemPlace::wornAt(*item.m_point)
                                             : ItemPlace::standing(inFront(animator, model)));
    }
    m_files.clear();
    if (!isOut) {
        JUNK_LOG_ERROR(TAG, "itemsFailed: set=", std::string_view(asked));
        m_port.report("itemsFailed", asked);
        return;
    }
    m_out = asked;
    m_port.report("itemsReady", asked);
}

Transform ItemStage::inFront(const Creator::Animator& animator, const Creator::CharacterModel& model) {
    const float floor = -model.standing().translation.y;
    return compose(model.standing(), Transform{.translation = {0.0f, floor, AHEAD * animator.legScale()}});
}

void ItemStage::setBody(const Creator::Animator& animator, const Creator::CharacterModel& model) {
    if (m_items != nullptr) {
        m_items->setBody(animator, model.body(), model.wornClothes());
    }
}

void ItemStage::advance(Creator::Animator& animator, const Creator::CharacterModel& model, float seconds) {
    if (m_items == nullptr) {
        animator.advance(seconds);
        return;
    }
    m_items->carrier().setSpot(inFront(animator, model));
    m_items->advance(animator, seconds, model.standing());
    if (!m_move.empty() && animator.clipOver() != m_moveClip) {
        m_port.report("performed", std::exchange(m_move, {}));
    }
}

}  // namespace MakersDozen::CharacterCreator
