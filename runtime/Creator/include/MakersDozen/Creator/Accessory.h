#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/HairCover.h"
#include "MakersDozen/Creator/ItemHolds.h"
#include "MakersDozen/Creator/WornAccessory.h"

namespace MakersDozen::Creator {

/// What lets hands take an accessory off and put it on.
struct AccessoryHandling {
    /// What the vertices of the accessory look like with one `Opening` open, in the axes of the item; empty without.
    struct Opened {
        std::vector<Junk::Core::Vec3> m_positions{};
        std::vector<Junk::Core::Vec3> m_normals{};
    };

    /// The pivot of its stiff part.
    std::uint16_t m_core = 0;
    /// The axes of the item from there: its origin is where it stands, and y is up.
    Junk::Core::Transform m_frame{};
    std::array<Opened, OPENING_COUNT> m_opened{};
    ItemHolds m_holds{};
};

/// An accessory as it was modelled on an average adult, worn in one way, such as on the left. Everything that moves
/// along with the body as one stiff piece shares a pivot, which follows places of the skin.
struct AccessoryModel {
    /// The materials of an accessory: the wearer's `WornAccessory::ZONES`, then what is always dark and always light.
    static constexpr std::size_t MATERIALS = WornAccessory::ZONES + 2;
    static constexpr std::size_t FOLLOWED = 4;
    static constexpr std::size_t BESIDE = 8;

    /// A place that decides how what hangs on it moves.
    struct Pivot {
        Junk::Core::Vec3 m_place{};
        /// Away from the skin.
        Junk::Core::Vec3 m_way{};
        /// How far it is outside of the skin, in metres.
        float m_height = 0.0f;
        /// The groups of anchors it follows and how much, in 255ths.
        std::array<std::uint8_t, FOLLOWED> m_groups{};
        std::array<std::uint8_t, FOLLOWED> m_shares{};
        /// The joints that move it and how much, in 255ths.
        std::array<std::uint8_t, FOLLOWED> m_joints{};
        std::array<std::uint8_t, FOLLOWED> m_weights{};
        /// Where it goes when the accessory is moved up, moved along or made larger all the way.
        Junk::Core::Vec3 m_up{};
        Junk::Core::Vec3 m_along{};
        Junk::Core::Vec3 m_grow{};
        /// The pivots next to it, itself when there are fewer.
        std::array<std::uint16_t, BESIDE> m_beside{};
        /// How much it goes along with the pivot that carries the accessory where that lies on something, from 0 to 1.
        float m_firmness = 0.0f;
    };

    struct Vertex {
        std::uint16_t m_pivot = 0;
        /// From the pivot.
        Junk::Core::Vec3 m_offset{};
        Junk::Core::Vec3 m_normal{};
        /// Where it is on its material, in metres.
        Junk::Core::Vec2 m_place{};
        std::uint8_t m_material = 0;
    };

    std::vector<Pivot> m_pivots{};
    std::vector<Vertex> m_vertices{};
    /// The triangles of its levels of detail, the finest first.
    std::array<std::vector<std::uint32_t>, 2> m_levels{};
    /// Points of the skin in groups that each move about as one, where every group starts, and where the points were
    /// when it was modelled.
    std::vector<std::uint16_t> m_anchors{};
    std::vector<std::uint32_t> m_groupStarts{0};
    std::vector<Junk::Core::Vec3> m_anchorRests{};
    /// Nothing for what stays on.
    std::optional<AccessoryHandling> m_handling{};
};

/// What an accessory lies on.
struct AccessoryGround {
    const ClothLayers* m_layers = nullptr;
    /// For every point of the layers, how far behind its place what lies over it is drawn, from -1 to 1. Less than 0 is
    /// in front.
    std::span<const float> m_behind{};
    /// The hair of the head and the middle of that; `nullptr` without hair.
    const HairCover* m_hair = nullptr;
    Junk::Core::Vec3 m_headMiddle{};
};

/// How an accessory lies on a body at rest.
struct FittedAccessory {
    /// As it is worn on the side that this one is on.
    WornAccessory m_worn{};
    /// Belongs to the `Accessory`.
    const AccessoryModel* m_model = nullptr;
    /// One for each vertex of the model.
    std::vector<Junk::Core::Vec3> m_positions{};
    std::vector<Junk::Core::Vec3> m_normals{};
    std::vector<float> m_behind{};
    /// The axes it has as an item, and how large it is, for one with `AccessoryModel::m_handling`.
    Junk::Core::Transform m_frame{};
};

/// An accessory that fits every body. Immutable.
class Accessory final {
public:
    /// Reads the arrays of a file of `data/creator/accessories`, for a skin of `skinPoints` points and a rig of
    /// `joints` joints. Returns `nullptr`, after logging the reason, when they are incomplete or do not fit together.
    [[nodiscard]] static std::unique_ptr<Accessory>
    create(const ArrayFile& file, std::size_t skinPoints, std::size_t joints);

    /// The accessory on `body` as it is `worn`, over `ground`: once, or twice when it is worn on both sides.
    [[nodiscard]] std::vector<FittedAccessory>
    fit(const WornAccessory& worn, const BodyShape& body, const AccessoryGround& ground) const;

    /// Whether hair lies flat beneath it.
    [[nodiscard]] bool pressesHair() const noexcept {
        return m_pressesHair;
    }

    /// Whether it is worn on the hair instead of on the skin.
    [[nodiscard]] bool isOverHair() const noexcept {
        return m_isOverHair;
    }

private:
    struct Settling {
        float m_lift = 0.0f;
        float m_behind = 0.0f;
    };

    Accessory() = default;

    struct Variant {
        const AccessoryModel* m_model = nullptr;
        WornSide m_side = WornSide::LEFT;
    };

    [[nodiscard]] std::vector<Variant> variantsOf(const WornAccessory& worn) const;
    /// How the skin that each group of the anchors of `model` is on differs from where it was modelled.
    [[nodiscard]] std::vector<Junk::Core::Transform> moved(const AccessoryModel& model, const BodyShape& body) const;
    /// How far a pivot at `place` that stands `height` over the skin moves along `way` to lie on `ground`, and how far
    /// behind its place it is drawn then.
    [[nodiscard]] Settling settled(
        const Junk::Core::Vec3& place,
        const Junk::Core::Vec3& way,
        float height,
        const AccessoryGround& ground) const;
    /// Lets the pivots of `model` beside those that something lifts rise with them, so that it keeps its shape.
    void even(const AccessoryModel& model, std::span<Settling> settlings) const;

    /// By how it is worn: an empty name, or as `left/` and, for rings, `left4/`.
    std::map<std::string, AccessoryModel, std::less<>> m_models;
    /// How far the pivots stay at least outside of what they lie on, in metres. Nothing when they stay where they are.
    std::optional<float> m_clearance{};
    /// Whether the pivots keep to their height over what they lie on.
    bool m_lies = false;
    bool m_keepsSize = false;
    bool m_isOverHair = false;
    bool m_pressesHair = false;
    /// How far around a pivot that something lifts the others rise with it, in metres.
    float m_stiffness = 0.0f;
    /// How much larger everything gets around its pivots when it is made larger all the way.
    float m_growth = 0.0f;
};

}  // namespace MakersDozen::Creator
