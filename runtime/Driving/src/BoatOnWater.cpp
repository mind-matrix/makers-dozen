#include "MakersDozen/Driving/BoatOnWater.h"

#include <array>
#include <cmath>
#include <cstddef>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/LinearColour.h"

namespace MakersDozen::Driving {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::Part;

namespace {

/// Mahogany under varnish.
constexpr Vec3 VARNISHED{0.17f, 0.055f, 0.018f};
/// How far from the middle of a boat, against half its length and half its width, the waves are that it rides on.
constexpr float RIDES_FROM = 0.55f;

/// `point` after turning around the line through the pivot of `part`, `angle` radians out to the left.
Vec3 swungOut(const Vehicles::RigPart& part, float angle, const Vec3& point) {
    return part.m_pivot + rotate(Quat::fromAxisAngle(part.m_axis, -angle), point - part.m_pivot);
}

}  // namespace

std::optional<Water::HullOpening> openingOf(const Vehicles::VehicleFrame& frame, const Transform& body) {
    const Vehicles::HullRoom& room = frame.m_boat.m_room;
    if (!frame.m_boat.m_isOpen) {
        return std::nullopt;
    }
    static_assert(Vehicles::HullRoom::PLACES == Water::HullOpening::PLACES);
    static_assert(Vehicles::HullRoom::HEIGHTS == Water::HullOpening::HEIGHTS);
    return Water::HullOpening{
        .m_place = body,
        .m_rear = room.m_rear,
        .m_front = room.m_front,
        .m_bottom = room.m_bottom,
        .m_top = room.m_top,
        .m_halfWidths = room.m_halfWidths};
}

Water::HullMirror mirrorOf(
    const Vehicles::VehicleRecipe& recipe,
    const Vehicles::VehicleFrame& frame,
    const Vehicles::VehicleRig& rig,
    const Vehicles::VehiclePlace& place) {
    const Vehicles::BoatMeasures& boat = frame.m_boat;
    const bool isVarnished = recipe.m_hullSkin == Vehicles::HullSkin::VARNISHED;
    Water::HullMirror mirror{
        .m_place = place.m_body,
        .m_rear = frame.m_hullTail,
        .m_front = frame.m_nose,
        .m_halfWidth = frame.m_halfWidth,
        .m_top = frame.m_waist.at(0.0f),
        .m_colour = isVarnished ? VARNISHED : Vehicles::linearColour(recipe.m_colour)};
    if (Vehicles::isSeaplane(frame.m_style)) {
        const Vehicles::PlateMeasures& wing = frame.m_aircraft.m_wingPlate;
        const Vec3 half{0.0f, 0.0f, 0.5f * (wing.m_tipRear.z - wing.m_tipFront.z)};
        for (std::size_t side = 0; side < mirror.m_sails.size(); ++side) {
            const Vec3 across{side == 0 ? 1.0f : -1.0f, 1.0f, 1.0f};
            const Vec3 inwards{-wing.m_rootFront.x, 0.0f, 0.0f};
            mirror.m_sails[side] = {
                {(wing.m_rootFront + inwards) * across,
                 (wing.m_rootRear + inwards) * across,
                 (wing.m_tipFront + half) * across},
                mirror.m_colour};
        }
        return mirror;
    }
    if (!Vehicles::isSailed(frame.m_style)) {
        return mirror;
    }
    const Vec3 cloth = Vehicles::linearColour(recipe.m_sailColour);
    const Vec3& gooseneck = rig[Part::BOOM].m_pivot;
    const Vec3& bow = rig[Part::JIB].m_pivot;
    const Vec3 clew = 3.0f * boat.m_mainSail.m_middle - boat.m_mastTop - gooseneck;
    const Vec3 forestay = rig[Part::JIB].m_axis;
    const Vec3 head = bow + forestay * (length(boat.m_mastTop - bow) * 0.8f);
    const Vec3 sheet = 3.0f * boat.m_jib.m_middle - head - bow;
    mirror.m_sails[0] = {{boat.m_mastTop, gooseneck, swungOut(rig[Part::BOOM], place.m_boat.m_boom, clew)}, cloth};
    mirror.m_sails[1] = {{head, bow, swungOut(rig[Part::JIB], place.m_boat.m_jib, sheet)}, cloth};
    return mirror;
}

Transform ridingOn(const Water::Lake& lake, const Vehicles::VehicleFrame& frame) {
    const float along = 0.5f * RIDES_FROM * (frame.m_nose - frame.m_tail);
    const float across = RIDES_FROM * frame.m_halfWidth;
    const float bow = lake.at(0.0f, along).m_height;
    const float stern = lake.at(0.0f, -along).m_height;
    const float left = lake.at(across, 0.0f).m_height;
    const float right = lake.at(-across, 0.0f).m_height;
    return {
        .translation = {0.0f, 0.25f * (bow + stern + left + right), 0.0f},
        .rotation = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, std::atan2(stern - bow, 2.0f * along)) *
                    Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::atan2(left - right, 2.0f * across))};
}

}  // namespace MakersDozen::Driving
