#include "MakersDozen/Creator/CharacterItems.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <locale>
#include <sstream>
#include <utility>

#include "Junk/Core/Log.h"
#include "Turns.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr float OPENS = 0.3f;
/// How far the places that stand for an item are from each other at most, in metres.
constexpr float APART = 0.02f;
/// For how long guides show that an item changed hands, in seconds.
constexpr float HANDOVER_SHOWN = 0.6f;

/// Places all over `item`, which is at `place`.
std::vector<Vec3> placesOn(const Item& item, const Transform& place) {
    std::vector<Vec3> places;
    const std::span<const Item::Vertex> vertices = item.vertices();
    const std::span<const std::uint32_t> triangles = item.triangles();
    for (std::size_t corner = 0; corner < triangles.size(); ++corner) {
        const std::size_t next = corner % 3 == 2 ? corner - 2 : corner + 1;
        const Vec3 from = transformPoint(place, vertices[triangles[corner]].m_position);
        const Vec3 way = transformPoint(place, vertices[triangles[next]].m_position) - from;
        const auto steps = static_cast<int>(std::ceil(length(way) / APART));
        for (int step = 0; step < steps; ++step) {
            places.push_back(from + way * (static_cast<float>(step) / static_cast<float>(steps)));
        }
    }
    return places;
}

}  // namespace

CharacterItems::CharacterItems(
    Junk::Render::ForwardRenderer& renderer,
    const Junk::Render::MaterialShaderLibrary& library,
    Junk::Render::SceneGraph& scene,
    Junk::Render::QualityTier tier) :
        m_renderer(renderer), m_library(library), m_scene(scene), m_tier(tier) {
}

CharacterItems::~CharacterItems() = default;

std::unique_ptr<CharacterItems> CharacterItems::create(
    Junk::Render::ForwardRenderer& renderer,
    const Junk::Render::MaterialShaderLibrary& library,
    Junk::Render::SceneGraph& scene,
    Junk::Render::QualityTier tier,
    const ArrayFile& holds,
    const BodySpace& space) {
    std::unique_ptr<CharacterItems> items(new CharacterItems(renderer, library, scene, tier));
    items->m_carrier = Carrier::create(holds, space);
    return items->m_carrier == nullptr ? nullptr : std::move(items);
}

bool CharacterItems::add(std::string_view name, std::unique_ptr<ArrayFile> file, const ItemPlace& place) {
    std::shared_ptr<const Item> item = Item::create(std::move(file));
    if (item == nullptr) {
        JUNK_LOG_ERROR(TAG, "addItemFailed: reason=file, item=", name);
        return false;
    }
    return add(name, std::move(item), place);
}

bool CharacterItems::add(std::string_view name, std::shared_ptr<const Item> item, const ItemPlace& place) {
    std::unique_ptr<ItemModel> model = ItemModel::create(m_renderer, m_library, m_scene, *item, m_tier);
    if (model == nullptr) {
        return false;
    }
    remove(name);
    const Carrier::ItemId id = m_carrier->add(item, place, name);
    m_shown.push_back(
        {.m_name = std::string(name), .m_id = id, .m_model = std::move(model), .m_item = std::move(item)});
    return true;
}

void CharacterItems::remove(std::string_view name) {
    const std::optional<Carrier::ItemId> id = find(name);
    if (id.has_value()) {
        m_carrier->remove(*id);
        std::erase_if(m_shown, [&](const Shown& shown) { return shown.m_id == *id; });
    }
}

CharacterItems::Shown* CharacterItems::shown(std::string_view name) noexcept {
    const auto found = std::ranges::find(m_shown, name, &Shown::m_name);
    return found == m_shown.end() ? nullptr : &*found;
}

std::optional<Carrier::ItemId> CharacterItems::find(std::string_view name) const noexcept {
    const auto found = std::ranges::find(m_shown, name, &Shown::m_name);
    return found == m_shown.end() ? std::nullopt : std::optional(found->m_id);
}

ItemModel* CharacterItems::model(std::string_view name) noexcept {
    Shown* const found = shown(name);
    return found == nullptr ? nullptr : found->m_model.get();
}

void CharacterItems::setOpen(std::string_view name, float share, float seconds) {
    if (Shown* const found = shown(name); found != nullptr) {
        found->m_opensTo = std::clamp(share, 0.0f, 1.0f);
        found->m_opens = std::abs(found->m_opensTo - found->m_open) / std::max(seconds, 1.0e-3f);
    }
}

void CharacterItems::setBody(const Animator& animator, const BodyShape& body, std::span<const WornCloth> clothes) {
    m_carrier->setBody(body, clothes, animator.fingerEnds());
    m_rest.assign(body.m_joints.size(), {});
    std::ranges::transform(
        body.m_joints, m_rest.begin(), [](const Vec3& joint) { return Transform{.translation = joint}; });
    for (Shown& shown : m_shown) {
        shown.m_rooms.clear();
    }
}

void CharacterItems::makeRoom(Animator& animator) {
    for (Shown& shown : m_shown) {
        const ItemPlace place = m_carrier->placeOf(shown.m_id);
        if (place.m_kind != ItemPlace::Kind::POINT || m_rest.empty() ||
            std::ranges::find(shown.m_rooms, place.m_point) != shown.m_rooms.end()) {
            continue;
        }
        shown.m_rooms.push_back(place.m_point);
        const AttachPoints& points = m_carrier->points();
        const Transform hangs =
            compose(points.at(place.m_point, m_rest), undone(shown.m_item->restingOn(place.m_point)));
        std::vector<Vec3> places = placesOn(*shown.m_item, hangs);
        const std::vector<JointInfluences> influences(
            places.size(),
            JointInfluences{.m_joints = {static_cast<std::uint8_t>(points.joint(place.m_point))}, .m_weights = {255}});
        animator.makeRoomFor({.m_positions = std::move(places), .m_influences = influences});
    }
}

void CharacterItems::act(std::string_view event, std::string_view payload) {
    if (event != "open" && event != "close") {
        std::vector<ItemPlace> before;
        std::ranges::transform(
            m_shown, std::back_inserter(before), [&](const Shown& shown) { return m_carrier->placeOf(shown.m_id); });
        m_carrier->act(event, payload);
        for (std::size_t at = 0; at < m_shown.size(); ++at) {
            const ItemPlace now = m_carrier->placeOf(m_shown[at].m_id);
            if (now.m_kind != before[at].m_kind || now.m_point != before[at].m_point) {
                m_handedOver = m_shown[at].m_id;
                m_handoverSeconds = HANDOVER_SHOWN;
            }
        }
        return;
    }
    std::istringstream words{std::string(payload)};
    words.imbue(std::locale::classic());
    std::string name;
    float seconds = OPENS;
    words >> name;
    if (words >> seconds; words.fail()) {
        seconds = OPENS;
    }
    if (shown(name) == nullptr) {
        JUNK_LOG_ERROR(TAG, "openFailed: reason=noItem, item=", std::string_view(name));
        return;
    }
    setOpen(name, event == "open" ? 1.0f : 0.0f, seconds);
}

void CharacterItems::advance(Animator& animator, float seconds, const Transform& standing) {
    makeRoom(animator);
    const float passed = animator.isPaused() ? 0.0f : seconds;
    animator.setHands(m_carrier->advance(passed, standing), m_carrier->palms());
    animator.advance(seconds);
    m_carrier->follow(animator);
    if (passed > 0.0f) {
        for (const Junk::Animation::FiredEvent& fired : animator.player().firedEvents()) {
            act(fired.m_event->m_name, fired.m_event->m_payload);
        }
    }
    for (Shown& shown : m_shown) {
        const float step = shown.m_opens * passed;
        shown.m_open += std::clamp(shown.m_opensTo - shown.m_open, -step, step);
        shown.m_model->setOpen(shown.m_open * shown.m_open * (3.0f - 2.0f * shown.m_open));
        shown.m_model->setPlace(compose(standing, m_carrier->at(shown.m_id)));
    }
    guide(animator, standing, passed);
}

void CharacterItems::guide(const Animator& animator, const Transform& standing, float seconds) {
    m_handoverSeconds = std::max(m_handoverSeconds - seconds, 0.0f);
    if (m_guides == nullptr) {
        return;
    }
    std::vector<HoldGuides::Mark> marks;
    for (std::size_t point = 0; point < ATTACH_POINT_COUNT; ++point) {
        const Transform place = m_carrier->points().at(static_cast<AttachPoint>(point), animator.globals());
        marks.push_back({.m_place = compose(standing, place), .m_kind = HoldGuides::Kind::POINT});
    }
    for (const Shown& shown : m_shown) {
        const bool isHandedOver = m_handoverSeconds > 0.0f && shown.m_id == m_handedOver;
        const Transform item = compose(standing, m_carrier->at(shown.m_id));
        for (const Hand hand : {Hand::LEFT, Hand::RIGHT}) {
            if (const Grip* const grip = shown.m_item->grip(hand); grip != nullptr) {
                marks.push_back(
                    {.m_place = compose(item, grip->m_place),
                     .m_kind = isHandedOver ? HoldGuides::Kind::HANDOVER : HoldGuides::Kind::GRIP});
            }
        }
    }
    m_guides->show(marks);
}

bool CharacterItems::setGuides(bool areShown) {
    if (!areShown) {
        m_guides.reset();
    } else if (m_guides == nullptr) {
        m_guides = HoldGuides::create(m_renderer, m_library, m_scene);
    }
    return areShown == (m_guides != nullptr);
}

Carrier& CharacterItems::carrier() noexcept {
    return *m_carrier;
}

}  // namespace MakersDozen::Creator
