#include "MakersDozen/Creator/Carrier.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <set>
#include <utility>

#include "Junk/Core/Log.h"
#include "Turns.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::array<Hand, 2> HANDS{Hand::LEFT, Hand::RIGHT};
constexpr std::array<AttachPoint, 2> PALMS{AttachPoint::LEFT_PALM, AttachPoint::RIGHT_PALM};
constexpr std::string_view SPOT = "spot";
/// How far a hand is on its way when its fingers begin to close.
constexpr float CLOSES = 0.6f;
/// How far the places that an item is kept out of the body at are from each other, in metres.
constexpr float OUTLINE_APART = 0.03f;
/// How fast an item gives way to the body: it has gone most of the way after two of these, in seconds.
constexpr float GIVES_WAY_IN = 0.03f;

float ease(float t) {
    const float held = std::clamp(t, 0.0f, 1.0f);
    return held * held * (3.0f - 2.0f * held);
}

/// What an event of a clip says after its name.
struct Words {
    std::vector<Hand> m_hands{};
    std::string_view m_where{};
    std::string_view m_name{};
    float m_seconds = Carrier::SETTLES;
};

Words wordsOf(std::string_view payload) {
    Words words;
    while (!payload.empty()) {
        const std::string_view word = payload.substr(0, payload.find(' '));
        payload.remove_prefix(std::min(word.size() + 1, payload.size()));
        float seconds = 0.0f;
        const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), seconds);
        if (word == "both") {
            words.m_hands = {Hand::LEFT, Hand::RIGHT};
        } else if (word == "left" || word == "right") {
            words.m_hands = {word == "left" ? Hand::LEFT : Hand::RIGHT};
        } else if (word == SPOT || findAttachPoint(word).has_value()) {
            words.m_where = word;
        } else if (error == std::errc() && end == word.data() + word.size()) {
            words.m_seconds = std::max(seconds, 0.0f);
        } else if (!word.empty()) {
            words.m_name = word;
        }
    }
    return words;
}

float rateFor(float seconds) {
    return 1.0f / std::max(seconds, 1.0e-3f);
}

}  // namespace

ItemPlace ItemPlace::standing(const Transform& place) noexcept {
    return {.m_kind = Kind::WORLD, .m_place = place};
}

ItemPlace ItemPlace::wornAt(AttachPoint point) noexcept {
    return {.m_kind = Kind::POINT, .m_point = point};
}

ItemPlace ItemPlace::heldIn(Hand hand) noexcept {
    return {.m_kind = hand == Hand::LEFT ? Kind::LEFT_HAND : Kind::RIGHT_HAND};
}

ItemPlace ItemPlace::heldInBothHands() noexcept {
    return {.m_kind = Kind::BOTH_HANDS};
}

std::unique_ptr<Carrier> Carrier::create(const ArrayFile& holds, const BodySpace& space) {
    std::unique_ptr<Carrier> carrier(new Carrier());
    carrier->m_points = AttachPoints::create(holds, space);
    carrier->m_grasps = HandGrasps::create(holds, space);
    return carrier->m_points == nullptr || carrier->m_grasps == nullptr ? nullptr : std::move(carrier);
}

void Carrier::setBody(const BodyShape& body, std::span<const WornCloth> clothes, std::span<const FingerEnd> ends) {
    m_points->fit(body, clothes);
    m_rest = body.m_joints;
    m_ends.assign(ends.begin(), ends.end());
    for (Carried& carried : m_items) {
        closeFingers(carried);
    }
}

void Carrier::closeFingers(Carried& carried) const {
    for (const Hand hand : HANDS) {
        const auto side = static_cast<std::size_t>(hand);
        const Grip* const grip = carried.m_holds->grip(hand);
        if (grip != nullptr && !m_ends.empty()) {
            carried.m_fingers[side] = m_grasps->around(*grip, palms()[side], m_rest, m_ends);
        }
    }
}

Carrier::ItemId Carrier::add(std::shared_ptr<const ItemHolds> item, const ItemPlace& place, std::string_view name) {
    Carried& carried = m_items.emplace_back(
        Carried{.m_id = m_nextId++, .m_name = std::string(name), .m_holds = std::move(item), .m_place = place});
    closeFingers(carried);
    for (const Hand hand : HANDS) {
        if (holds(place, hand) && carried.m_holds->grip(hand) != nullptr) {
            m_holds.push_back({.m_hand = hand, .m_id = carried.m_id, .m_share = 1.0f, .m_rate = 1.0f});
        }
    }
    if (!m_globals.empty()) {
        carried.m_at = inClips(carried);
    }
    return carried.m_id;
}

void Carrier::remove(ItemId id) {
    for (Hold& hold : m_holds) {
        if (hold.m_id == id) {
            letGo(hold, SETTLES);
        }
    }
    std::erase_if(m_items, [&](const Carried& carried) { return carried.m_id == id; });
}

void Carrier::refit(ItemId id, std::shared_ptr<const ItemHolds> item) {
    if (Carried* const carried = find(id); carried != nullptr) {
        carried->m_holds = std::move(item);
        closeFingers(*carried);
    }
}

void Carrier::setOutline(ItemId id, std::span<const Vec3> places) {
    Carried* const carried = find(id);
    if (carried == nullptr) {
        return;
    }
    carried->m_outline.clear();
    std::set<std::array<int, 3>> taken;
    for (const Vec3& place : places) {
        const auto cell = [](float at) { return static_cast<int>(std::floor(at / OUTLINE_APART)); };
        if (taken.insert({cell(place.x), cell(place.y), cell(place.z)}).second) {
            carried->m_outline.push_back(place);
        }
    }
}

void Carrier::letGo(Hold& hold, float seconds) const {
    if (!hold.m_left.has_value() && !m_globals.empty()) {
        const AttachPoint palm = PALMS[static_cast<std::size_t>(hold.m_hand)];
        hold.m_left = m_globals[m_points->joint(palm)];
    }
    hold.m_rate = -rateFor(seconds);
}

bool Carrier::holds(const ItemPlace& place, Hand hand) noexcept {
    return place.m_kind == ItemPlace::Kind::BOTH_HANDS || place.m_kind == ItemPlace::heldIn(hand).m_kind;
}

void Carrier::move(ItemId id, const ItemPlace& place, float seconds) {
    Carried* const carried = find(id);
    if (carried == nullptr) {
        return;
    }
    bring(*carried, place, seconds);
    for (Hold& hold : m_holds) {
        if (hold.m_id == id && !holds(place, hold.m_hand)) {
            letGo(hold, seconds);
        }
    }
    for (const Hand hand : HANDS) {
        if (holds(place, hand)) {
            reach(hand, id, seconds);
        }
    }
}

void Carrier::bring(Carried& carried, const ItemPlace& place, float seconds) {
    if (!m_globals.empty()) {
        Transform at = carried.m_at;
        at.translation = at.translation - carried.m_aside;
        carried.m_from = goalOf(carried);
        carried.m_from.m_place = compose(undone(frameOf(carried.m_from)), at);
        carried.m_seconds = seconds;
    }
    carried.m_place = place;
    carried.m_passed = 0.0f;
}

bool Carrier::reach(Hand hand, ItemId id, float seconds) {
    const Carried* const carried = find(id);
    if (carried == nullptr || carried->m_holds->grip(hand) == nullptr) {
        JUNK_LOG_ERROR(TAG, "reachFailed: reason=noGrip, item=", id);
        return false;
    }
    bool isHeld = false;
    for (Hold& hold : m_holds) {
        if (hold.m_hand == hand && hold.m_id == id && !hold.m_left.has_value()) {
            hold.m_rate = std::max(rateFor(seconds), hold.m_rate);
            isHeld = true;
        } else if (hold.m_hand == hand && hold.m_rate > 0.0f) {
            letGo(hold, seconds);
        }
    }
    if (!isHeld) {
        m_holds.push_back({.m_hand = hand, .m_id = id, .m_rate = rateFor(seconds)});
    }
    return true;
}

void Carrier::release(Hand hand, float seconds) {
    for (Hold& hold : m_holds) {
        if (hold.m_hand == hand && hold.m_rate > 0.0f) {
            hold.m_rate = -rateFor(seconds);
        }
    }
}

void Carrier::setSpot(const Transform& spot) noexcept {
    m_spot = spot;
}

bool Carrier::act(std::string_view event, std::string_view payload) {
    const bool isReach = event == "reach";
    const bool isTake = event == "take";
    const bool isPut = event == "put";
    if (!isReach && !isTake && !isPut && event != "release") {
        return false;
    }
    const Words words = wordsOf(payload);
    if (event == "release") {
        for (const Hand hand : words.m_hands) {
            release(hand, words.m_seconds);
        }
        return true;
    }
    Carried* const carried = called(words.m_name);
    if (carried == nullptr || (isPut ? words.m_where.empty() : words.m_hands.empty())) {
        JUNK_LOG_ERROR(TAG, "actFailed: event=", event, ", payload=", payload);
        return true;
    }
    for (const Hand hand : words.m_hands) {
        reach(hand, carried->m_id, words.m_seconds);
    }
    if (isPut) {
        const std::optional<AttachPoint> point = findAttachPoint(words.m_where);
        bring(*carried, point.has_value() ? ItemPlace::wornAt(*point) : ItemPlace::standing(m_spot), words.m_seconds);
    } else if (isTake) {
        const bool isBoth = words.m_hands.size() > 1;
        bring(
            *carried,
            isBoth ? ItemPlace::heldInBothHands() : ItemPlace::heldIn(words.m_hands.front()),
            words.m_seconds);
    }
    return true;
}

FollowingPlace Carrier::goalOf(const Carried& carried) const {
    const Grip* const left = carried.m_holds->grip(Hand::LEFT);
    const Grip* const right = carried.m_holds->grip(Hand::RIGHT);
    switch (carried.m_place.m_kind) {
        case ItemPlace::Kind::WORLD:
            return {.m_place = compose(undone(m_standing), carried.m_place.m_place)};
        case ItemPlace::Kind::POINT:
            return {
                .m_base = FollowingPlace::Base::JOINT,
                .m_joint = m_points->joint(carried.m_place.m_point),
                .m_place = compose(
                    m_points->onJoint(carried.m_place.m_point),
                    undone(carried.m_holds->restingOn(carried.m_place.m_point)))};
        case ItemPlace::Kind::LEFT_HAND:
            return {
                .m_base = FollowingPlace::Base::LEFT_HAND,
                .m_place = left == nullptr ? palms()[0] : compose(palms()[0], undone(left->m_place))};
        case ItemPlace::Kind::RIGHT_HAND:
            return {
                .m_base = FollowingPlace::Base::RIGHT_HAND,
                .m_place = right == nullptr ? palms()[1] : compose(palms()[1], undone(right->m_place))};
        case ItemPlace::Kind::BOTH_HANDS:
            break;
    }
    return {
        .m_base = FollowingPlace::Base::BOTH_HANDS,
        .m_place = left == nullptr || right == nullptr
                       ? Transform{}
                       : undone(betweenPalms(left->m_place.translation, right->m_place.translation))};
}

float Carrier::gone(const Carried& carried) noexcept {
    return carried.m_passed >= carried.m_seconds ? 1.0f : ease(carried.m_passed / carried.m_seconds);
}

Transform Carrier::frameOf(const FollowingPlace& place) const {
    switch (place.m_base) {
        case FollowingPlace::Base::CHARACTER:
            return {};
        case FollowingPlace::Base::JOINT:
            return m_globals[place.m_joint];
        case FollowingPlace::Base::LEFT_HAND:
            return m_wristsInClips[0];
        case FollowingPlace::Base::RIGHT_HAND:
            return m_wristsInClips[1];
        case FollowingPlace::Base::BOTH_HANDS:
            break;
    }
    return m_betweenHands;
}

Transform Carrier::inClips(const Carried& carried) const {
    const FollowingPlace goal = goalOf(carried);
    const Transform at = compose(frameOf(goal), goal.m_place);
    const float share = gone(carried);
    return share >= 1.0f ? at : between(compose(frameOf(carried.m_from), carried.m_from.m_place), at, share);
}

void Carrier::clear(Carried& carried, const Animator& animator) const {
    float held = 0.0f;
    for (const Hand hand : HANDS) {
        if (holds(carried.m_place, hand)) {
            held = std::max(held, 1.0f - animator.handFreedom(static_cast<std::size_t>(hand)));
        }
    }
    Vec3 wanted{};
    if (held > 0.0f && !carried.m_outline.empty()) {
        const Transform at = inClips(carried);
        std::vector<Vec3> places(carried.m_outline.size());
        std::ranges::transform(
            carried.m_outline, places.begin(), [&](const Vec3& place) { return transformPoint(at, place); });
        wanted = animator.wayOut(places) * (held * gone(carried));
    }
    const float steps = m_step / GIVES_WAY_IN;
    const Vec3 missing = carried.m_aside - wanted;
    const Vec3 change = carried.m_asideSpeed + missing;
    carried.m_aside = wanted + (missing + change * steps) * std::exp(-steps);
    carried.m_asideSpeed = (carried.m_asideSpeed - change * steps) * std::exp(-steps);
}

HandTask Carrier::taskOf(const Hold& hold) const {
    const auto side = static_cast<std::size_t>(hold.m_hand);
    HandTask task{.m_hand = hold.m_hand, .m_reach = ease(hold.m_share), .m_grasp = ease(hold.m_share / CLOSES)};
    const Carried* const carried = find(hold.m_id);
    if (hold.m_left.has_value() || carried == nullptr) {
        task.m_to.m_place = hold.m_left.value_or(Transform{});
        task.m_fingers = m_grasps->held(0, hold.m_hand, 0.0f);
        return task;
    }
    const Grip& grip = *carried->m_holds->grip(hold.m_hand);
    task.m_from = carried->m_from;
    task.m_to = goalOf(*carried);
    task.m_gone = gone(*carried);
    task.m_wrist = compose(grip.m_place, undone(palms()[side]));
    task.m_aside = carried->m_aside;
    const FingerTurns open = m_grasps->held(m_grasps->find(grip.m_grasp).value_or(0), hold.m_hand, 0.0f);
    const float closed = ease((hold.m_share - CLOSES) / (1.0f - CLOSES));
    for (std::size_t joint = 0; joint < open.size(); ++joint) {
        task.m_fingers[joint] = slerp(open[joint], carried->m_fingers[side][joint], closed);
    }
    return task;
}

std::span<const HandTask> Carrier::advance(float seconds, const Transform& standing) {
    m_standing = standing;
    m_step = seconds;
    for (Carried& carried : m_items) {
        carried.m_passed += seconds;
    }
    for (Hold& hold : m_holds) {
        hold.m_share = std::clamp(hold.m_share + hold.m_rate * seconds, 0.0f, 1.0f);
    }
    std::erase_if(m_holds, [](const Hold& hold) { return hold.m_rate < 0.0f && hold.m_share == 0.0f; });
    m_tasks.clear();
    for (const Hold& hold : m_holds) {
        m_tasks.push_back(taskOf(hold));
    }
    return m_tasks;
}

void Carrier::follow(const Animator& animator) {
    m_globals.assign(animator.globals().begin(), animator.globals().end());
    m_wristsInClips = animator.wristsInClips();
    m_betweenHands = animator.betweenHands();
    for (Carried& carried : m_items) {
        carried.m_at = inClips(carried);
        carried.m_at.translation = carried.m_at.translation + carried.m_aside;
        for (const Hold& hold : m_holds) {
            const auto side = static_cast<std::size_t>(hold.m_hand);
            if (hold.m_id == carried.m_id && carried.m_place.m_kind == ItemPlace::heldIn(hold.m_hand).m_kind) {
                const Transform wrist = m_globals[m_points->joint(PALMS[side])];
                const Transform inHand = compose(palms()[side], undone(carried.m_holds->grip(hold.m_hand)->m_place));
                carried.m_at =
                    between(carried.m_at, compose(wrist, inHand), std::min(ease(hold.m_share), gone(carried)));
            }
        }
        clear(carried, animator);
    }
}

Carrier::Carried* Carrier::find(ItemId id) noexcept {
    const auto found = std::ranges::find(m_items, id, &Carried::m_id);
    return found == m_items.end() ? nullptr : &*found;
}

const Carrier::Carried* Carrier::find(ItemId id) const noexcept {
    const auto found = std::ranges::find(m_items, id, &Carried::m_id);
    return found == m_items.end() ? nullptr : &*found;
}

Carrier::Carried* Carrier::called(std::string_view name) noexcept {
    const auto found = name.empty() ? m_items.begin() : std::ranges::find(m_items, name, &Carried::m_name);
    return found == m_items.end() ? nullptr : &*found;
}

Transform Carrier::at(ItemId id) const {
    const Carried* const carried = find(id);
    return carried == nullptr ? Transform{} : carried->m_at;
}

std::optional<FollowingPlace> Carrier::belongs(ItemId id, std::string_view mark) const {
    const Carried* const carried = find(id);
    if (carried == nullptr) {
        return std::nullopt;
    }
    const std::optional<Transform> place = mark.empty() ? Transform{} : carried->m_holds->mark(mark);
    if (!place.has_value()) {
        return std::nullopt;
    }
    FollowingPlace goal = goalOf(*carried);
    goal.m_place = compose(goal.m_place, *place);
    return goal;
}

std::optional<Transform> Carrier::inWorld(ItemId id, std::string_view mark) const {
    const Carried* const carried = find(id);
    if (carried == nullptr) {
        return std::nullopt;
    }
    const std::optional<Transform> place = mark.empty() ? Transform{} : carried->m_holds->mark(mark);
    return place.has_value() ? std::optional(compose(m_standing, compose(carried->m_at, *place))) : std::nullopt;
}

ItemPlace Carrier::placeOf(ItemId id) const {
    const Carried* const carried = find(id);
    return carried == nullptr ? ItemPlace{} : carried->m_place;
}

bool Carrier::isBusy(Hand hand) const noexcept {
    return std::ranges::any_of(m_holds, [&](const Hold& hold) { return hold.m_hand == hand && hold.m_rate > 0.0f; });
}

const AttachPoints& Carrier::points() const noexcept {
    return *m_points;
}

const HandGrasps& Carrier::grasps() const noexcept {
    return *m_grasps;
}

std::array<Transform, 2> Carrier::palms() const noexcept {
    return {m_points->onJoint(PALMS[0]), m_points->onJoint(PALMS[1])};
}

}  // namespace MakersDozen::Creator
