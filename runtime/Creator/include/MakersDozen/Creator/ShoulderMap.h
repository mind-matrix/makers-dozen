#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// How far a posed body's shoulders, arms and chest reach, with the clothes on them, in every direction from the middle
/// of the chest. Hair stays outside of them with a single look-up, on the CPU and, as `reaches`, in a shader.
class ShoulderMap final : public SkinDistanceInterface {
public:
    /// How many directions around the body the map holds, and how many from below to above.
    static constexpr std::size_t AROUND = 48;
    static constexpr std::size_t RISES = 28;
    /// The sine of how far below level the lowest directions are; the highest are straight up.
    static constexpr float LOWEST_RISE = -0.92f;

    /// Prepares maps of the bodies of `space`, which must outlive the map. Returns `nullptr`, after logging the reason,
    /// when the rig lacks a joint the map needs.
    [[nodiscard]] static std::unique_ptr<ShoulderMap> create(const BodySpace& space);

    /// Follows `body` in `clothes` from now on. `covered` says for each vertex of its surface whether clothes hide it.
    void dress(const BodyShape& body, const std::vector<bool>& covered, std::span<const WornCloth> clothes);

    /// Measures the body as `moved`, which takes places at rest to where each joint has moved them.
    void pose(std::span<const Junk::Core::Transform> moved);

    /// What the map is measured from, on the posed body.
    [[nodiscard]] const Junk::Core::Vec3& centre() const noexcept;

    /// The reach in every direction, in metres: a row per rise, from below, each from the front to the left and around.
    [[nodiscard]] std::span<const float> reaches() const noexcept;

    /// How far the posed body reaches in the direction `way`, of length 1.
    [[nodiscard]] float reach(const Junk::Core::Vec3& way) const;

    /// About how far `point`, near the posed body, is from its surface, and the way out of it. Far inside, as where an
    /// arm reaches out through long hair, the distance goes back to 0, so that the arm does not carry the hair along.
    [[nodiscard]] SurfaceDistance at(const Junk::Core::Vec3& point) const override;

private:
    /// A place on the surface at rest and the joints it moves with.
    struct Place {
        Junk::Core::Vec3 m_rest{};
        JointInfluences m_influences{};
    };

    /// The four directions around one, by their index, and how near each is.
    struct Corners {
        std::array<std::size_t, 4> m_at{};
        std::array<float, 4> m_shares{};
    };

    /// One over the reach in every direction, which changes evenly along a flat back, on a grid of some fineness.
    struct Grid {
        Grid(std::size_t around, std::size_t rises);

        /// What the grid holds between its places; `around` is at least -1.
        [[nodiscard]] float between(float around, float rise) const;

        std::size_t m_around;
        std::size_t m_rises;
        std::vector<float> m_nearness;
        /// 1 where a place on the body has been found, or 0.
        std::vector<float> m_known;
    };

    explicit ShoulderMap(const BodySpace& space);
    [[nodiscard]] static Corners cornersOf(const Junk::Core::Vec3& way);

    /// Leaves out places that lie under others at rest.
    void keepOutermost();

    /// Blends directions in which no place was found from those around them, by way of ever coarser grids, and evens
    /// out the reaches a little.
    void fillGaps();

    const BodySpace& m_space;
    /// How much of what each joint carries belongs to the shoulders, arms or chest, from 0 to 1.
    std::vector<float> m_follows;
    std::array<std::size_t, 2> m_shoulders{};
    std::size_t m_chest = 0;
    Junk::Core::Vec3 m_restCentre{};
    Junk::Core::Vec3 m_centre{};
    std::vector<Place> m_places;
    std::vector<float> m_reaches;
    std::vector<float> m_weights;
    /// Each half as fine as the one before.
    std::array<Grid, 5> m_grids{Grid{AROUND, RISES}, Grid{24, 14}, Grid{12, 7}, Grid{6, 4}, Grid{3, 2}};
};

}  // namespace MakersDozen::Creator
