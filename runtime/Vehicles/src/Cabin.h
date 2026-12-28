#pragma once

#include "Hull.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// The surface of the left half of a cabin above the body: a wall of windows and pillars, and the roof.
///
/// A place on the wall is `around` and `up`. `around` runs from the middle of the windscreen, 0, over its edge, 1,
/// along the side to the edge of the rear window, 2, and to its middle, 3. `up` runs from the body, 0, to the edge of
/// the roof, 1, and over that edge to where the roof begins, 2.
class Cabin final {
public:
    Cabin(const VehicleFrame& frame, const Hull& hull);

    /// The wall at `up`; `isEdge` says on which side of 1 a point belongs to the edge of the roof.
    [[nodiscard]] SheetPoint wall(float around, float up, bool isEdge) const;
    [[nodiscard]] SheetPoint wall(float around, float up) const;

    /// The outline of the roof.
    [[nodiscard]] Junk::Core::Vec3 edge(float around) const;

    [[nodiscard]] SheetPoint roof(float across, float along) const;

    /// Where `around` is on the side for the place `along` at the top of the wall.
    [[nodiscard]] float aroundAtTop(float along) const noexcept;

    /// The line up the side from the place `foot` along the vehicle, at the foot of the wall, to the place `top` at its
    /// top, straight when it is seen from the side: `around` over `up`. The places are moved as little as it takes for
    /// the line to be on the side.
    [[nodiscard]] Curve upright(float foot, float top) const;

    /// How far along the vehicle the foot of the windscreen, or of the rear window, is at `across`.
    [[nodiscard]] float windscreenFoot(float across) const;
    [[nodiscard]] float rearWindowFoot(float across) const;

    /// Where the side of the wall begins at its foot and at its top, and where it ends at its foot, along the vehicle.
    [[nodiscard]] float footFront() const noexcept;
    [[nodiscard]] float topFront() const noexcept;
    [[nodiscard]] float footRear() const noexcept;

private:
    /// A plan of the wall at one height.
    struct Ring {
        float m_front = 0.0f;
        float m_frontCorner = 0.0f;
        float m_rearCorner = 0.0f;
        float m_rear = 0.0f;
        float m_frontSquareness = 3.0f;
        float m_rearSquareness = 3.0f;
    };

    /// A point of a plan: where it is and which way is out.
    struct RingPoint {
        float m_along = 0.0f;
        float m_across = 0.0f;
        float m_outAlong = 0.0f;
    };

    [[nodiscard]] static RingPoint ringAt(const Ring& ring, float around);
    [[nodiscard]] Junk::Core::Vec3 place(float around, float up) const;
    [[nodiscard]] float footAlong(float across, float middle) const;
    /// Where `around` is on the side for the place `along` at `up`.
    [[nodiscard]] float aroundAt(float along, float up) const;
    /// How far the edge of the roof at `top` rises from the wall to the roof.
    [[nodiscard]] float edgeHeight(const RingPoint& top) const noexcept;
    /// How far the wall bows outwards at `around`, against its length.
    [[nodiscard]] float bowAt(float around) const noexcept;
    /// How far a roof falls towards its rear at most to run into a slanted rear window without a kink inwards.
    [[nodiscard]] float flowingFall() const noexcept;
    [[nodiscard]] float roofLine(float along) const noexcept;
    [[nodiscard]] float roofHalfWidth(float along) const noexcept;
    [[nodiscard]] float roofHeight(float across, float along) const;

    VehicleFrame m_frame{};
    const Hull& m_hull;
    Ring m_foot{};
    Ring m_top{};
    float m_edgeReach = 0.0f;
    float m_roofMiddle = 0.0f;
    float m_roofFall = 0.0f;
    /// Whether the rear window slants so much that the roof runs into it.
    bool m_isFastAtRear = false;
};

}  // namespace MakersDozen::Vehicles
