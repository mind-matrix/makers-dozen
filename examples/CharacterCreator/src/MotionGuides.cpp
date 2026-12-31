#include "MotionGuides.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/CharacterPlace.h"

namespace MakersDozen::CharacterCreator {

using Creator::HoldGuides;
using Junk::Core::Transform;

MotionGuides::MotionGuides(const Surroundings& surroundings) : m_surroundings(surroundings) {
}

void MotionGuides::show(bool areShown) {
    if (areShown == (m_marks != nullptr)) {
        return;
    }
    m_marks = areShown ? HoldGuides::create(m_surroundings.m_renderer, m_surroundings.m_shaders, m_surroundings.m_scene)
                       : nullptr;
    m_reported.clear();
    m_surroundings.m_port.report("playing", "");
}

void MotionGuides::update(const Creator::Animator& animator, std::string_view playing) {
    if (m_marks == nullptr) {
        return;
    }
    const Creator::CharacterPlace& place = animator.place();
    const Transform standing{.translation = place.m_position, .rotation = turnOf(place)};
    std::vector<HoldGuides::Mark> marks;
    const Creator::Contacts contacts = animator.contacts();
    for (const auto& limbs : {contacts.m_feet, contacts.m_hands}) {
        for (const std::optional<Transform>& touched : limbs) {
            if (touched.has_value()) {
                marks.push_back({.m_place = compose(standing, *touched), .m_kind = HoldGuides::Kind::CONTACT});
            }
        }
    }
    m_marks->show(marks);
    if (playing != m_reported) {
        m_reported = playing;
        m_surroundings.m_port.report("playing", playing);
    }
}

}  // namespace MakersDozen::CharacterCreator
