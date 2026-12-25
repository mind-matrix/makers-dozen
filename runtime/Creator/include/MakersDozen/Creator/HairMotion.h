#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// A part of the body hair rests against: its surface at rest, and where the part has moved from there, now and when
/// the hair was last moved on.
struct HairObstacle {
    const SkinDistanceInterface* m_skin = nullptr;
    Junk::Core::Transform m_moved{};
    Junk::Core::Transform m_movedBefore{};
    /// The height, at rest, above which it lets hair through.
    float m_highest = 1.0e3f;
    /// The furthest from the middle, along x at rest, at which the skin keeps hair out. Ears lie beyond it, so hair
    /// does not catch on them.
    float m_widest = 1.0e3f;
    /// How far outside of the skin hair stays, for clothes on it.
    float m_padding = 0.0f;
};

/// Swings a few guide hairs; the strands around them follow. A guide is a chain of nodes whose first one is held by the
/// head. Between frames the nodes keep their speed, are drawn down and back to the style's shape, keep their distances
/// and stay out of the body. Hair that lies on the skull moves with the head. Hair that hangs goes on to hang when the
/// head looks up or down, and to lie where it lies on the body when the head turns, so that it twists at the neck. The
/// further it hangs, the less it keeps its shape: long hair drapes over whatever body is under it.
class HairMotion final {
public:
    HairMotion() = default;

    /// Prepares guides at rest, each with `nodes` nodes, one after the other in `points`. `stiffness`, from 0 to 1, is
    /// how firmly they keep their shape, `holds` how firmly each node keeps its place on the head, and `gaps` how far
    /// each stays off the skin.
    HairMotion(
        std::vector<Junk::Core::Vec3> points,
        std::vector<float> holds,
        std::vector<float> gaps,
        std::size_t nodes,
        float stiffness);

    /// Moves the guides at rest by `by`, for hair that goes on to another head, and stops them there.
    void carry(const Junk::Core::Vec3& by);

    /// Moves every guide with the head at once and stops it. `body` is how the body under the head is turned.
    void settle(const Junk::Core::Transform& head, const Junk::Core::Quat& body = Junk::Core::Quat::identity());

    /// Moves the guides on by `seconds` in air that moves at `wind`, in metres a second. `head` takes points at rest to
    /// where the head has moved them, and `body` is how the body under it is turned. Returns whether the guides have
    /// moved; `seconds` that are too short for a step are kept for the next call.
    bool advance(
        float seconds,
        const Junk::Core::Transform& head,
        const Junk::Core::Vec3& wind,
        std::span<const HairObstacle> obstacles,
        const Junk::Core::Quat& body = Junk::Core::Quat::identity());

    /// How far the node `index` is from where it would be if the hair were a part of the head.
    [[nodiscard]] Junk::Core::Vec3 swung(std::size_t index) const;

    /// How far off `skin` the hair around the node `index` may stand, in metres: as far as the node where the guide
    /// lies on the skin, `padding` off it, or hangs from such a place, and further the longer ago it left it. Hair that
    /// lies on something is pressed flat, although it moves with a guide that is in the middle of its lock.
    [[nodiscard]] std::vector<float> heightsOver(const SkinDistanceInterface& skin, float padding) const;

    /// How the hair along the guides has swung, in curves without kinks at the nodes: `swingsPerGuide` places per
    /// guide, evenly spaced from the first node to the last. xyz: as `swung`. w: as `heightsOver`.
    [[nodiscard]] std::vector<Junk::Core::Vec4> swings(const SkinDistanceInterface& skin, float padding) const;
    [[nodiscard]] std::size_t swingsPerGuide() const noexcept;

    /// The guides at rest.
    [[nodiscard]] std::span<const Junk::Core::Vec3> rest() const noexcept;
    [[nodiscard]] std::size_t nodesPerGuide() const noexcept;

private:
    /// How the hair at the node `index` is turned, which follows on hair turned by `above`.
    [[nodiscard]] Junk::Core::Quat hanging(std::size_t index, const Junk::Core::Quat& above) const;

    /// Works out where the nodes would be if the hair had the shape of its style.
    void style();

    /// Moves the guides on by one step, against `obstacles` that have come `share` of their way.
    void step(float seconds, const Junk::Core::Vec3& wind, std::span<const HairObstacle> obstacles, float share);

    std::vector<Junk::Core::Vec3> m_rest;
    std::vector<float> m_holds;
    std::vector<float> m_gaps;
    /// How much each node hangs, from 0 where the hair tilts with the head to 1.
    std::vector<float> m_hangs;
    /// How much each node turns with the body instead of the head, from 0 to 1.
    std::vector<float> m_lies;
    /// Where the style's shape has each node, now and one step before.
    std::vector<Junk::Core::Vec3> m_styled;
    std::vector<Junk::Core::Vec3> m_styledBefore;
    std::vector<Junk::Core::Vec3> m_places;
    std::vector<Junk::Core::Vec3> m_before;
    /// The parts of the body as far as they have come in a step.
    std::vector<HairObstacle> m_obstacles;
    std::size_t m_nodes = 0;
    float m_stiffness = 0.5f;
    float m_owed = 0.0f;
    float m_clock = 0.0f;
    /// Where the head was after the last frame.
    Junk::Core::Transform m_head{};
    Junk::Core::Quat m_body = Junk::Core::Quat::identity();
};

}  // namespace MakersDozen::Creator
