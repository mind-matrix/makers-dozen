#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// The few points of a garment that swing; the cloth between them follows. `training/creator_export/drape.py` picks
/// them.
struct ClothNodes {
    /// One point of cloth.
    struct Node {
        /// Its vertex of the garment's surface.
        std::uint16_t m_vertex = 0;
        /// How far it can swing from where the body carries it, in metres. 0 where the garment is held.
        float m_swing = 0.0f;
        /// Where down is at rest for the cloth of someone who stands.
        Junk::Core::Vec3 m_down{};
        /// Whether it is on a sleeve, which limbs do not push aside.
        bool m_isSleeve = false;
    };

    /// Two neighbours and how much longer the cloth between them is on someone who stands than at rest.
    struct Link {
        std::array<std::uint16_t, 2> m_nodes{};
        float m_stretch = 1.0f;
    };

    std::vector<Node> m_nodes{};
    std::vector<Link> m_links{};
    std::vector<std::array<std::uint16_t, 3>> m_triangles{};

    /// Reads the arrays of a `garments/*.mdca` file whose surface has `surfaceSize` vertices. Returns `nullptr` when it
    /// has none, or, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<ClothNodes> create(const ArrayFile& file, std::size_t surfaceSize);
};

/// How a kind of cloth moves.
struct ClothFeel {
    /// In kilograms a square metre: the lighter, the more the wind takes it along.
    float m_weight = 0.2f;
    /// How far it swings, as a share of how far cotton does. Stiff cloth swings less.
    float m_limpness = 1.0f;
};

/// A round limb that cloth lies on, thicker or thinner from one end to the other.
struct ClothLimb {
    Junk::Core::Vec3 m_from{};
    Junk::Core::Vec3 m_to{};
    float m_fromRadius = 0.0f;
    float m_toRadius = 0.0f;
    /// How much of the way out of it cloth is pushed, from 0 to 1.
    float m_pushes = 1.0f;
};

/// How deep `point` is inside of `limb`, in metres; 0 when it is outside.
[[nodiscard]] float depthIn(const ClothLimb& limb, const Junk::Core::Vec3& point);

/// What to add to a point of cloth on the side `aside` of the body for it to be no deeper than `depth` inside of
/// `limb`: the way there across the limb and towards that side.
[[nodiscard]] Junk::Core::Vec3
wayOut(const ClothLimb& limb, const Junk::Core::Vec3& point, const Junk::Core::Vec3& aside, float depth);

/// Lets the cloth of a garment lag behind the body, hang down when the body tilts it, and give way to the wind. Between
/// frames the nodes keep their speed, are drawn back to where the garment hangs, keep their distances, and stay off the
/// skin.
class ClothMotion final {
public:
    ClothMotion() = default;

    /// Prepares `nodes` of a garment that hangs as `shape` at rest and follows the joints by `influences`. `gaps` are
    /// how far each node may move towards the skin. `limbs`, as they are at rest, push the cloth aside once they come
    /// closer to it than at rest. `feel` is that of the garment's cloth.
    ClothMotion(
        const ClothNodes& nodes,
        const SurfaceShape& shape,
        std::span<const JointInfluences> influences,
        std::vector<float> gaps,
        std::span<const ClothLimb> limbs,
        const ClothFeel& feel = {});

    /// Moves the cloth on by `seconds`. `moved` takes points at rest to where each joint has moved them; `air`
    /// is what the air does to the character; `limbs` are those given at first, where they are now. After a jump, or
    /// the first time, the cloth hangs at once.
    void advance(
        float seconds,
        std::span<const Junk::Core::Transform> moved,
        const Air& air,
        std::span<const ClothLimb> limbs);

    /// Lets the cloth hang at once the next time it is moved on.
    void settle();

    /// How far each node is from where the body would carry it.
    [[nodiscard]] Junk::Core::Vec3 swung(std::size_t node) const;

    /// How much the cloth at each node has turned: what to add to its unit normal.
    [[nodiscard]] Junk::Core::Vec3 leant(std::size_t node) const;

    [[nodiscard]] std::size_t size() const noexcept;

private:
    /// A node of the garment at rest.
    struct Resting {
        Junk::Core::Vec3 m_place{};
        Junk::Core::Vec3 m_outward{};
        /// Away from the middle line of the body.
        Junk::Core::Vec3 m_aside{};
        Junk::Core::Vec3 m_down{};
        JointInfluences m_influences{};
        float m_swing = 0.0f;
        float m_gap = 0.0f;
        bool m_isSleeve = false;
    };

    struct Link {
        std::array<std::uint16_t, 2> m_nodes{};
        float m_length = 0.0f;
    };

    /// How a node lies on a limb at rest.
    struct Lying {
        /// How deep inside of the limb it is.
        float m_depth = 0.0f;
        /// How much the limb points towards it, from -1 to 1.
        float m_towards = 0.0f;
    };

    /// Where the body carries a node.
    struct Carried {
        Junk::Core::Vec3 m_place{};
        Junk::Core::Vec3 m_outward{};
        /// Away from the middle line of the body.
        Junk::Core::Vec3 m_aside{};
        Junk::Core::Vec3 m_down{};
    };

    [[nodiscard]] std::vector<Carried> carry(std::span<const Junk::Core::Transform> moved) const;
    void step(float share, const std::vector<Carried>& goals, const Air& air, std::span<const ClothLimb> limbs);
    void hold(std::size_t node, const Carried& carried);
    void shade(std::span<const Junk::Core::Vec3> places, std::vector<Junk::Core::Vec3>& normals) const;

    /// The push of a wind of one metre a second, in metres a second squared.
    float m_windPush = 0.0f;
    std::vector<Resting> m_resting;
    std::vector<Link> m_links;
    std::vector<std::array<std::uint16_t, 3>> m_triangles;
    std::vector<Carried> m_carried;
    std::vector<ClothLimb> m_limbs;
    /// All limbs of a node, then the next node.
    std::vector<Lying> m_lying;
    std::vector<Junk::Core::Vec3> m_places;
    std::vector<Junk::Core::Vec3> m_before;
    std::vector<Junk::Core::Vec3> m_normals;
    std::vector<Junk::Core::Vec3> m_carriedNormals;
    float m_owed = 0.0f;
    float m_clock = 0.0f;
};

}  // namespace MakersDozen::Creator
