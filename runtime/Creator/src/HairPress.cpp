#include "MakersDozen/Creator/HairPress.h"

#include <utility>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Creator {

using Junk::Core::Transform;
using Junk::Core::Vec3;

HairPress::HairPress(std::shared_ptr<const Room> room, const Transform& placed) :
        m_room(std::move(room)), m_placed(placed) {
}

float HairPress::roomAt(const Vec3& point) const {
    const Vec3 away = point - transformPoint(m_placed, m_room->m_middle);
    return m_room->m_heights.at(rotate(conjugate(m_placed.rotation), away)) * m_placed.scale.x;
}

void HairPress::press(std::span<Vec3> points, const SkinDistanceInterface& skin) const {
    const Vec3 middle = transformPoint(m_placed, m_room->m_middle);
    for (Vec3& point : points) {
        const float height = skin.at(point).m_distance;
        const float over = height - roomAt(point);
        if (over > 0.0f && height < FAR_AWAY) {
            point += normalize(middle - point) * over;
        }
    }
}

}  // namespace MakersDozen::Creator
