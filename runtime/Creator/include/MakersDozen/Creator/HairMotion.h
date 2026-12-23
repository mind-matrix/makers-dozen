#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// A part of the body hair rests against: its surface at rest, and where the part has moved from there.
struct HairObstacle {
    const SkinDistanceInterface* m_skin = nullptr;
    Junk::Core::Transform m_moved{};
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
/// and stay out of the body.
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

    /// Moves every guide with the head at once and stops it.
    void settle(const Junk::Core::Transform& head);

    /// Moves the guides on by `seconds` in air that moves at `wind`, in metres a second. `head` takes points at rest to
    /// where the head has moved them.
    void advance(
        float seconds,
        const Junk::Core::Transform& head,
        const Junk::Core::Vec3& wind,
        std::span<const HairObstacle> obstacles);

    /// How far the node `index` is from where it would be if the hair were a part of the head.
    [[nodiscard]] Junk::Core::Vec3 swung(std::size_t index) const;

    /// The guides at rest.
    [[nodiscard]] std::span<const Junk::Core::Vec3> rest() const noexcept;
    [[nodiscard]] std::size_t nodesPerGuide() const noexcept;

private:
    void step(
        float seconds,
        const Junk::Core::Transform& head,
        const Junk::Core::Vec3& wind,
        std::span<const HairObstacle> obstacles);

    std::vector<Junk::Core::Vec3> m_rest;
    std::vector<float> m_holds;
    std::vector<float> m_gaps;
    std::vector<Junk::Core::Vec3> m_places;
    std::vector<Junk::Core::Vec3> m_before;
    std::size_t m_nodes = 0;
    float m_stiffness = 0.5f;
    float m_owed = 0.0f;
    float m_clock = 0.0f;
    /// Where the head was after the last frame, and after the last step.
    Junk::Core::Transform m_head{};
    Junk::Core::Transform m_stepped{};
};

}  // namespace MakersDozen::Creator
