#include "Between.h"

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Driving {

using Junk::Core::Transform;

Transform between(const Transform& from, const Transform& to, float share) {
    return {
        .translation = lerp(from.translation, to.translation, share),
        .rotation = slerp(from.rotation, to.rotation, share)};
}

}  // namespace MakersDozen::Driving
