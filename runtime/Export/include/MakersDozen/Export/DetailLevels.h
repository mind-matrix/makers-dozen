/// \file
/// A character in several levels of detail.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/JointFit.h"
#include "MakersDozen/Export/MeshLayers.h"
#include "MakersDozen/Export/MeshSimplifier.h"

namespace MakersDozen::Export {

/// What a level of detail is made of.
struct LevelPlan {
    /// About how many triangles it has in all.
    std::size_t m_triangles = 0;
    /// Meshes that it gets as they are.
    std::vector<Mesh> m_ready{};
    /// Meshes that are simplified for it, together with what the level before had of such.
    std::vector<Mesh> m_sources{};
    /// For each joint the one that takes its place, or nothing where every joint stays.
    std::vector<std::uint16_t> m_heirs{};
    /// How many joints move a point at most.
    std::size_t m_mostJoints = MOST_INFLUENCES;
};

/// A mesh that is worn on top of another, both by name.
struct Covering {
    std::string m_over{};
    std::string m_under{};
    /// Whether what is covered is left out, rather than kept under the upper mesh.
    bool m_leavesOut = false;
};

/// Makes levels of detail, each from the one before, whose meshes all stay as close to where they were as each other.
/// Those of a level that has fewer joints follow the rest of them.
/// The work is cut into short steps.
class DetailLevels final {
public:
    /// Prepares `plans`, the most detailed first, of meshes whose joints move as `moments` tells. `foci` are as
    /// `MeshSimplifier` takes them. What `coverings` names stays covered where it is simplified much. Precondition: a
    /// mesh that is both over and under others is under them first.
    DetailLevels(
        std::vector<LevelPlan> plans,
        JointMoments moments,
        std::vector<Focus> foci = {},
        std::vector<Covering> coverings = {});

    /// Goes on for a moment. Returns whether something is left to do.
    bool step();

    /// The share of the work that is done, from 0 to 1.
    [[nodiscard]] float progress() const noexcept;

    /// Hands over the levels. Precondition: `step` has returned `false`.
    [[nodiscard]] std::vector<Level> levels();

private:
    /// A try to get by with a number of triangles.
    struct Try {
        float m_stray = 0.0f;
        std::size_t m_triangles = 0;
        std::vector<std::vector<std::uint32_t>> m_left{};
    };

    /// A mesh of a level that lies under another, by their places among its meshes.
    struct Layer {
        std::size_t m_over = 0;
        std::size_t m_under = 0;
        CoveredLayer m_covered;
    };

    void begin();
    /// How far the surface may stray in the next try, or nothing when the last will do.
    [[nodiscard]] std::optional<float> nextStray() const;
    /// Makes simple meshes of what the last try has left.
    void simplify();
    /// Lets some more points follow the joints that the level has. Returns whether there are more.
    bool fitJoints();
    /// Puts one of the simple meshes under another as it is at the moment `moment`. Returns whether there is more to
    /// do.
    bool keepCovered();
    /// Finds out which points of what `covering` covers did lie under it `before`, and puts them there again.
    void tuck(const Covering& covering, std::span<const Mesh> before);
    /// Leaves out the triangles of which each corner was covered `before`, by whatever leaves out what it covers.
    void leaveOut(std::span<const Mesh> before);

    std::vector<LevelPlan> m_plans;
    JointMoments m_moments;
    std::vector<Focus> m_foci;
    std::vector<Covering> m_coverings;
    std::vector<Level> m_levels{};
    /// How many triangles are left for what is simplified.
    std::size_t m_room = 0;
    std::vector<MeshSimplifier> m_simplifiers{};
    std::vector<Try> m_tries{};
    /// The meshes of the level, once a try will do, and how far their surfaces have strayed.
    std::vector<Mesh> m_simple{};
    float m_stray = 0.0f;
    bool m_isSimple = false;
    /// The next point that gets its joints.
    std::size_t m_mesh = 0;
    std::size_t m_point = 0;
    /// What lies under something else in the level, and how often that was seen to: at each moment, one after the
    /// other.
    std::vector<Layer> m_layers{};
    std::size_t m_tucks = 0;
};

}  // namespace MakersDozen::Export
