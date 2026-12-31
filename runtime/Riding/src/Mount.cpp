#include "MakersDozen/Riding/Mount.h"

namespace MakersDozen::Riding {

Mount mountOf(const Vehicles::Vehicle& vehicle, const Junk::Core::Transform& body, const Junk::Core::Vec3& velocity) {
    Mount mount{.m_body = body, .m_velocity = velocity};
    for (std::size_t part = 0; part < mount.m_parts.size(); ++part) {
        mount.m_parts[part] = vehicle.placeOf(static_cast<Vehicles::Part>(part));
    }
    return mount;
}

}  // namespace MakersDozen::Riding
