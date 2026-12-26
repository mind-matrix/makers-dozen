#pragma once

#include <cstddef>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/JointFit.h"

namespace MakersDozen::Export {

/// How two layers of cloth lie on each other.
struct Tuck {
    /// How far the lower one stays under the upper one, in metres.
    float m_gap = 0.0f;
    /// How far from the upper one the lower one is looked for, in metres.
    float m_reach = 0.0f;
    /// How far a point of the lower one is moved at most, in metres.
    float m_most = 0.0f;
};

/// Which points of `under` lie under `over`, no further than `reach` metres from it.
[[nodiscard]] std::vector<bool> coveredBy(const Mesh& under, const Mesh& over, float reach);

/// Keeps a mesh under one that is worn on top of it. Looks only at triangles that have a point which was covered, and
/// only at places that face the same way as the upper mesh does there. What lies past an open edge of that stays as it
/// is.
class CoveredLayer final {
public:
    /// Remembers where the points of `under` are. `covered` says which of them the upper mesh covers.
    CoveredLayer(const Mesh& under, std::vector<bool> covered, const Tuck& tuck);

    /// Pulls `under` in wherever it sticks out of `over` or is too close to it, and lets what is close to `over` follow
    /// the joints that `over` follows there.
    void tuck(Mesh& under, const Mesh& over) const;

    /// Pulls `under` in at rest wherever it sticks out of `over`, or is too close to it, once the joints of both have
    /// moved as at the moment `moment`.
    void keep(Mesh& under, const Mesh& over, const JointMoments& moments, std::size_t moment) const;

private:
    /// Puts back whatever is too far from where it was.
    void limit(Mesh& under) const;

    std::vector<Junk::Core::Vec3> m_home;
    std::vector<bool> m_covered;
    Tuck m_tuck;
};

}  // namespace MakersDozen::Export
