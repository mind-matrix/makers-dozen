#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// The surface of the left half of a body below its windows: a wall that wraps around it, and what covers it.
///
/// A place on the wall is `around` and `up`. `around` runs from the middle of the nose, 0, over the corner of the nose,
/// 1, along the side to the corner of the tail, 2, and to the middle of the tail, 3. `up` runs from the sill, 0, to the
/// line under the shoulder, 1, and over the shoulder to its top edge, 2.
///
/// The wall is bent sharply along two lines, and smooth between them: the one under the shoulder, and a lower one,
/// which is the top of the bumpers at the ends (`BUMPER_TOP`) and pressed into the doors at the sides (`SWAGE`).
class Hull final {
public:
    /// The lower line, up the wall: at the ends and at the sides.
    static constexpr float BUMPER_TOP = 0.52f;
    static constexpr float SWAGE = 0.30f;
    /// How many creases each half of the bonnet has.
    static constexpr std::size_t CREASES = 2;

    explicit Hull(const VehicleFrame& frame);

    /// Which piece of the wall a point on one of the lines belongs to: below the lower one, between them or above.
    enum class Side : std::uint32_t {
        FOOT,
        WALL,
        SHOULDER,
    };

    [[nodiscard]] SheetPoint wall(float around, float up, Side side) const;

    /// The wall at `up`, on the side that `up` lies on.
    [[nodiscard]] SheetPoint wall(float around, float up) const;

    /// The top edge of the wall.
    [[nodiscard]] Junk::Core::Vec3 edge(float around) const;

    /// What covers the body above the place `across` and `along`: the bonnet and the boot, or what would be there under
    /// the cabin.
    [[nodiscard]] SheetPoint cover(float across, float along) const;

    /// The height of that, for less work than the whole point.
    [[nodiscard]] float coverHeight(float across, float along) const;

    /// The bonnet on the strip `strip` between its creases: 0 is the one in the middle and `CREASES` the outermost.
    [[nodiscard]] SheetPoint cover(float across, float along, std::size_t strip) const;

    /// How far from the middle a crease of the bonnet is at `along`, and where around the nose it ends. The bonnet is
    /// bent sharply along its creases, and hollow outside each.
    [[nodiscard]] float creaseAt(std::size_t crease, float along) const noexcept;
    [[nodiscard]] float creaseEnd(std::size_t crease) const noexcept;

    /// The cover at `share` of the way from the middle of the body to the edge at `around`.
    [[nodiscard]] SheetPoint coverTowards(float around, float share) const;

    /// Where `around` is at `along` on the side.
    [[nodiscard]] float aroundAt(float along) const noexcept;

    /// `up` on the wall at the height `height`, at `around`.
    [[nodiscard]] float upAt(float around, float height) const;

    /// Where `around` is `distance` metres along the wall from the middle of the nose, or of the tail.
    [[nodiscard]] float aroundFromNose(float distance) const;
    [[nodiscard]] float aroundFromTail(float distance) const;

    /// How many metres along the wall `around` is from the middle of the nose.
    [[nodiscard]] float distanceAt(float around) const noexcept;

    /// Half the width of the body at `along` and `height`, also between the corners of its ends.
    [[nodiscard]] float insideAt(float along, float height) const;

    /// Half the width of the top edge of the wall at `along` on the side.
    [[nodiscard]] float edgeAt(float along) const noexcept;

    /// The angle above the axle `axle` at which a curve of `radius` around its wheel is `room` above the lower edge of
    /// the wall: ahead of the wheel for an `ahead` of 1 and behind it for -1.
    [[nodiscard]] float archEnd(const Axle& axle, float radius, float ahead, float room) const;

    /// Where the corners of the nose and of the tail end and the sides begin, along the vehicle.
    [[nodiscard]] float noseCorner() const noexcept;
    [[nodiscard]] float tailCorner() const noexcept;

private:
    [[nodiscard]] Junk::Core::Vec3 place(float around, float up, Side side) const;
    [[nodiscard]] float sillAt(float along) const noexcept;
    /// How high `up` is on the wall at `along`, from 0 to 1.
    [[nodiscard]] float heightAt(float along, float up) const;
    /// How far the feet of the doors draw in at `along`, which they do not beside the arches.
    [[nodiscard]] float footDepthAt(float along) const noexcept;
    [[nodiscard]] float bulgeAt(float along, float height) const noexcept;
    [[nodiscard]] float coverHeight(float across, float along, std::size_t strip) const;
    [[nodiscard]] std::size_t stripAt(float across, float along) const noexcept;

    /// A crease, seen from above: a straight line.
    struct Crease {
        /// Where around the nose it ends.
        float m_end = 0.0f;
        /// How far from the middle it is at the foot of the windscreen, and how much further one metre behind that.
        float m_atCowl = 0.0f;
        float m_spread = 0.0f;
    };

    static constexpr std::size_t MEASURED = 97;

    VehicleFrame m_frame{};
    float m_noseCorner = 0.0f;
    float m_tailCorner = 0.0f;
    /// How far each of `MEASURED` places evenly around the wall is from the middle of the nose.
    std::array<float, MEASURED> m_distances{};
    std::array<Crease, CREASES> m_creases{};
};

}  // namespace MakersDozen::Vehicles
