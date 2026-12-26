#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/BroadFit.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/GarmentDesign.h"
#include "MakersDozen/Creator/GarmentWear.h"
#include "MakersDozen/Creator/PatternFit.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// How far a garment keeps from the skin, in metres.
struct GarmentFit {
    /// The least distance everywhere.
    float m_least = 0.002f;
    /// The least and most distance around the waist, where one garment lies over another.
    float m_leastAtWaist = 0.0f;
    float m_mostAtWaist = 1.0f;
    /// As in `GarmentDesign`.
    float m_looseness = 0.0f;
};

/// The most pieces a garment is sewn from.
inline constexpr std::size_t MOST_PANELS = 64;

/// The pattern pieces a garment is sewn from, laid flat next to each other in its texture.
struct GarmentPanels {
    struct Panel {
        /// Which of `PicturePlace` it lies on; `PicturePlace::COUNT` for the small ones such as collars.
        PicturePlace m_place = PicturePlace::COUNT;
        /// What to add to a point of the texture, in metres, to have its way from the middle of the place: to the right
        /// as seen from outside, and down.
        Junk::Core::Vec2 m_origin{};
    };

    /// How wide the texture is, in metres of cloth.
    float m_side = 1.0f;
    std::vector<Panel> m_panels{};
};

/// The skin that a vertex of a garment lies on: the joints that move it and the unit vector away from it, over 127.
struct SkinUnder {
    JointInfluences m_influences{};
    std::array<std::int8_t, 4> m_away{0, 127, 0, 0};
};

/// The four nodes a vertex of a garment swings with and their weights, which sum to 255; all 0 when it does not swing.
struct NodeInfluences {
    std::array<std::uint16_t, 4> m_nodes{};
    std::array<std::uint8_t, 4> m_weights{};
    /// Whether the vertex is on a sleeve, which the legs do not push aside.
    bool m_isSleeve = false;
};

/// A piece of clothing bound to the body's cage, so it fits every body. Immutable.
class Garment final {
public:
    /// Reads the arrays of a `garments/*.mdca` file for a cage of `cageSize` vertices and a body surface of
    /// `bodySurfaceSize`. Returns `nullptr`, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<Garment>
    create(const ArrayFile& file, std::size_t cageSize, std::size_t bodySurfaceSize);

    /// The garment on `body`, kept from the skin as `fit` asks where it is not stiff.
    [[nodiscard]] SurfaceShape shape(const BodyShape& body, const GarmentFit& fit) const;

    [[nodiscard]] const RefinedSurface& surface() const noexcept;

    /// The skin under each surface vertex. Where there is none, its joints are the garment's own.
    [[nodiscard]] std::span<const SkinUnder> skinUnder() const noexcept;

    /// The way away from the skin at each point of `shape`, a shape of this garment: one for the outside of the cloth,
    /// its inside and its edges alike. Its normals when the garment does not know its skin.
    [[nodiscard]] std::vector<Junk::Core::Vec3> outward(const SurfaceShape& shape) const;

    /// The nodes the garment swings with; `nullptr` when it does not.
    [[nodiscard]] const ClothNodes* nodes() const noexcept;

    /// The nodes each surface vertex swings with.
    [[nodiscard]] std::span<const NodeInfluences> nodeInfluences() const noexcept;

    /// Whether the garment hangs over the legs rather than around each.
    [[nodiscard]] bool hangsOverLegs() const noexcept;

    /// The share of the way to what is underneath that the garment's cloth may swing inwards.
    [[nodiscard]] float inwardShare() const noexcept;

    /// The loose piece, such as a tied bow, that each surface vertex belongs to, counted from 1; 0 for all others.
    [[nodiscard]] std::span<const std::uint8_t> loosePieces() const noexcept;

    /// The pieces it is sewn from. None when it cannot be designed, such as shoes.
    [[nodiscard]] const GarmentPanels& panels() const noexcept;

    /// How it is worn, for a garment that a game brought; `nullptr` for those that come with the creator.
    [[nodiscard]] const GarmentWear* wear() const noexcept;

    /// Whether the body stands on it.
    [[nodiscard]] bool isFootwear() const noexcept;

    /// Whether the garment hides the body's surface vertex `vertex` from every side.
    [[nodiscard]] bool covers(std::size_t vertex) const noexcept;

    /// Whether the garment lies over the body's surface vertex `vertex`, even if it can be seen through an opening.
    [[nodiscard]] bool liesOver(std::size_t vertex) const noexcept;

private:
    /// What a vertex keeps to when the body changes.
    enum class Hold : std::uint8_t {
        /// The skin under it.
        SKIN,
        /// The other vertices that are bound like it, so that the garment keeps its shape.
        STIFF,
        /// The same, but at its height over the floor.
        STIFF_ON_FLOOR,
        /// The skin under it, but at any distance, for cloth that spans the crease of an armpit.
        SPANNING,
        COUNT,
    };

    struct Binding {
        std::array<std::uint16_t, 3> m_references{};
        std::array<float, 3> m_weights{};
        Junk::Core::Vec3 m_offset{};
        Hold m_hold = Hold::SKIN;
    };

    /// A vertex on the chest, whose cloth spans the hollows of the body instead of following them.
    struct Ironed {
        std::uint16_t m_vertex = 0;
        std::array<std::uint16_t, 4> m_beside{};
        /// The way out of the trunk. The skin's own normals face each other across a hollow and would gather the cloth.
        Junk::Core::Vec3 m_way{};
        float m_hold = 0.0f;
    };

    Garment() = default;
    [[nodiscard]] static std::optional<std::vector<Ironed>> readIroned(const ArrayFile& file, std::size_t count);
    /// The direction away from the skin that `binding` lies on.
    [[nodiscard]] static Junk::Core::Vec3 outwards(const Binding& binding, const BodyShape& body);
    void iron(std::span<Junk::Core::Vec3> cage) const;

    std::vector<Binding> m_bindings;
    std::unique_ptr<BroadFit> m_broadFit;
    std::vector<Ironed> m_ironed;
    /// How the widest cut moves each vertex, in metres.
    std::vector<Junk::Core::Vec3> m_widens;
    std::optional<PatternFit> m_pattern;
    std::array<std::array<std::uint16_t, 2>, 3> m_scaleReferences{};
    std::array<float, 3> m_scaleLengths{};
    std::unique_ptr<RefinedSurface> m_surface;
    std::vector<SkinUnder> m_skinUnder;
    bool m_knowsSkin = false;
    std::vector<std::uint8_t> m_covered;
    std::vector<std::uint8_t> m_under;
    std::vector<std::uint8_t> m_loosePieces;
    std::unique_ptr<ClothNodes> m_nodes;
    std::vector<NodeInfluences> m_nodeInfluences;
    bool m_hangsOverLegs = false;
    float m_inwardShare = 0.0f;
    GarmentPanels m_panels{};
    std::optional<GarmentWear> m_wear{};
};

}  // namespace MakersDozen::Creator
