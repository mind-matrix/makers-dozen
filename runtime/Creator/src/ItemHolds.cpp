#include "MakersDozen/Creator/ItemHolds.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;

constexpr std::array<std::string_view, 2> HANDS{"left", "right"};

/// The places `<prefix>Places` and `<prefix>Turns` of a file; nothing when there are not `count` of them.
std::optional<std::vector<Transform>> placesOf(const ArrayFile& file, const std::string& prefix, std::size_t count) {
    const auto places = file.array<float>(prefix + "Places");
    const auto turns = file.array<float>(prefix + "Turns");
    if (places.size() != count * 3 || turns.size() != count * 4) {
        return std::nullopt;
    }
    std::vector<Transform> read(count);
    for (std::size_t at = 0; at < count; ++at) {
        read[at].translation = {places[at * 3], places[at * 3 + 1], places[at * 3 + 2]};
        read[at].rotation = normalize(Quat{turns[at * 4], turns[at * 4 + 1], turns[at * 4 + 2], turns[at * 4 + 3]});
    }
    return read;
}

}  // namespace

std::optional<ItemHolds> ItemHolds::read(const ArrayFile& file, const std::string& prefix) {
    ItemHolds holds;
    return holds.readGrips(file, prefix) && holds.readPlaces(file, prefix) ? std::optional(std::move(holds))
                                                                           : std::nullopt;
}

bool ItemHolds::readGrips(const ArrayFile& file, const std::string& prefix) {
    if (!file.has(prefix + "grips")) {
        return true;
    }
    const std::vector<std::string> names = file.lines(prefix + "grips");
    const std::optional<std::vector<Transform>> places = placesOf(file, prefix + "grip", names.size());
    const auto box = file.array<float>(prefix + "gripBox");
    const auto size = file.array<std::uint16_t>(prefix + "gripBoxSize");
    const auto around = file.array<std::int8_t>(prefix + "gripAround");
    if (!places.has_value() || box.size() != 4 || size.size() != 3) {
        return false;
    }
    const GridBox grid{.m_least = {box[0], box[1], box[2]}, .m_spacing = box[3], .m_size = {size[0], size[1], size[2]}};
    if (around.size() != grid.count() * names.size()) {
        return false;
    }
    const float scale = file.scale(prefix + "gripAround");
    for (std::size_t at = 0; at < names.size(); ++at) {
        const std::size_t gap = names[at].find('\t');
        const auto hand = std::ranges::find(HANDS, std::string_view(names[at]).substr(0, gap));
        if (gap == std::string::npos || hand == HANDS.end()) {
            return false;
        }
        std::vector<float> distances(grid.count());
        std::ranges::transform(
            around.subspan(at * grid.count(), grid.count()), distances.begin(), [&](std::int8_t distance) {
                return static_cast<float>(distance) * scale;
            });
        m_grips.push_back(
            {.m_hand = static_cast<Hand>(std::distance(HANDS.begin(), hand)),
             .m_grasp = names[at].substr(gap + 1),
             .m_place = (*places)[at],
             .m_around = DistanceField(grid, std::move(distances))});
    }
    return true;
}

bool ItemHolds::readPlaces(const ArrayFile& file, const std::string& prefix) {
    const std::vector<std::string> rests = file.lines(prefix + "rests");
    const std::vector<std::string> marks = file.lines(prefix + "marks");
    const auto placesFor = [&](const std::string& kind, std::size_t count) {
        return count == 0 ? std::optional(std::vector<Transform>{}) : placesOf(file, prefix + kind, count);
    };
    const std::optional<std::vector<Transform>> restPlaces = placesFor("rest", rests.size());
    const std::optional<std::vector<Transform>> markPlaces = placesFor("mark", marks.size());
    if (!restPlaces.has_value() || !markPlaces.has_value()) {
        return false;
    }
    for (std::size_t at = 0; at < rests.size(); ++at) {
        const std::optional<AttachPoint> point = findAttachPoint(rests[at]);
        if (!point.has_value()) {
            return false;
        }
        m_rests[static_cast<std::size_t>(*point)] = (*restPlaces)[at];
    }
    for (std::size_t at = 0; at < marks.size(); ++at) {
        m_marks.push_back({.m_name = marks[at], .m_place = (*markPlaces)[at]});
    }
    return true;
}

const Grip* ItemHolds::grip(Hand hand) const noexcept {
    const auto found = std::ranges::find(m_grips, hand, &Grip::m_hand);
    return found == m_grips.end() ? nullptr : &*found;
}

Transform ItemHolds::restingOn(AttachPoint point) const noexcept {
    return m_rests[static_cast<std::size_t>(point)];
}

void ItemHolds::setRest(AttachPoint point, const Transform& place) noexcept {
    m_rests[static_cast<std::size_t>(point)] = place;
}

std::optional<Transform> ItemHolds::mark(std::string_view name) const noexcept {
    const auto found = std::ranges::find(m_marks, name, &Mark::m_name);
    return found == m_marks.end() ? std::nullopt : std::optional(found->m_place);
}

std::span<const ItemHolds::Mark> ItemHolds::marks() const noexcept {
    return m_marks;
}

ItemHolds ItemHolds::scaled(float scale) const {
    ItemHolds holds = *this;
    for (Grip& grip : holds.m_grips) {
        grip.m_place.translation = grip.m_place.translation * scale;
    }
    for (Transform& rest : holds.m_rests) {
        rest.translation = rest.translation * scale;
    }
    for (Mark& mark : holds.m_marks) {
        mark.m_place.translation = mark.m_place.translation * scale;
    }
    return holds;
}

}  // namespace MakersDozen::Creator
