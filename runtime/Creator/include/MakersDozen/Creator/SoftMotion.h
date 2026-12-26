#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/ClothMotion.h"
#include "MakersDozen/Creator/HairMotion.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/MuscleMotion.h"
#include "MakersDozen/Creator/ShoulderMap.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// The garments of a character, the shoes and the teeth, from the outermost layer in.
enum class ClothSlot : std::size_t {
    OUTER,
    TOP,
    BOTTOM,
    SHOES,
    TEETH,
    COUNT,
};

/// What gives way, swings and swells on a character while an `Animator` moves its joints: the muscles under its skin,
/// the shoulders its hair lies on, its clothes and its hair. A copy goes on by itself from where the original is.
class SoftMotion final {
public:
    static constexpr std::size_t THIGHS = 2;
    /// How many garments a character can wear: those of `ClothSlot`, then the game's own.
    static constexpr std::size_t GARMENTS = static_cast<std::size_t>(ClothSlot::COUNT) + MOST_OWN_GARMENTS;
    /// How far hair stays off the shoulders and their clothes, in metres.
    static constexpr float OFF_THE_SHOULDERS = 0.005f;

    /// The joints of the rig that soft parts hang on.
    struct Joints {
        std::size_t m_head = 0;
        std::size_t m_chest = 0;
        std::array<std::size_t, THIGHS> m_hips{};
        std::array<std::size_t, THIGHS> m_knees{};
    };

    /// A garment that swings.
    struct Cloth {
        ClothMotion m_motion{};
        /// The thighs it hangs over, at rest, or none.
        std::vector<ClothLimb> m_thighs{};
        /// Whether it ends at the hips, so that a thigh that is raised high takes its side of it along. Cloth that
        /// reaches further down spans both thighs, and only both together take it along.
        bool m_endsAtHips = false;
    };

    /// The guide hairs, and the space around the head that keeps them off the skull.
    struct Hair {
        HairMotion m_motion{};
        std::shared_ptr<const HeadSpace> m_head{};
        /// How large the head is against the template's.
        float m_scale = 1.0f;
    };

    /// Prepares the muscles and shoulders of the bodies of `space`, which `body.mdca` describes and which must outlive
    /// the motion. Returns `nullptr`, after logging the reason, when either lacks what they need.
    [[nodiscard]] static std::unique_ptr<SoftMotion> create(const ArrayFile& body, const BodySpace& space);

    /// Goes over to `body`, whose muscles have the `strength`, from 0 to 1.
    void shape(const BodyShape& body, float strength);
    /// Puts `clothes` on the shoulders of `body`. `covered` says for each vertex of its surface whether they hide it.
    void dress(const BodyShape& body, const std::vector<bool>& covered, std::span<const WornCloth> clothes);
    /// Lets `cloth` swing as the garment `garment`, in place of the one before. Precondition: `garment < GARMENTS`.
    void wear(std::size_t garment, Cloth cloth);
    /// Lets `hair` swing, starting out at rest and falling onto the body within a few frames; none when it is too
    /// short.
    void hang(std::optional<Hair> hair);
    /// Moves the hair at rest by `by`, for hair that goes on to another head, as large as `scale` tells.
    void carryHair(const Junk::Core::Vec3& by, float scale);

    /// Moves everything on by `seconds`, to where `animator` has the joints now, on a character at `place`. Everything
    /// that swings does so along the axes of the world, measured from where the character stands.
    void advance(const Animator& animator, float seconds, const CharacterPlace& place = {});

    /// What takes points at rest to where each joint has moved them, turned with the character.
    [[nodiscard]] std::span<const Junk::Core::Transform> moved() const noexcept;
    [[nodiscard]] const MuscleMotion& muscles() const noexcept;
    [[nodiscard]] const ShoulderMap& shoulders() const noexcept;
    [[nodiscard]] const Cloth& cloth(std::size_t garment) const;
    /// The thighs of `cloth(garment)` where they are now.
    [[nodiscard]] std::vector<ClothLimb> thighs(std::size_t garment) const;
    /// How much either thigh, the left one first, takes the cloth of `cloth(garment)` along, from 0 to 1: that cloth
    /// moves with the skin under it instead of hanging from the trunk, as it does on a person who crouches.
    [[nodiscard]] std::array<float, THIGHS> takesAlong(std::size_t garment) const;
    /// The guide hairs; `nullptr` when the hair does not swing.
    [[nodiscard]] const HairMotion* hair() const noexcept;
    [[nodiscard]] const Joints& joints() const noexcept;

private:
    SoftMotion(const Joints& joints, MuscleMotion muscles, ShoulderMap shoulders);

    void swingHair(float seconds);

    Joints m_joints{};
    AirFlow m_flow{};
    MuscleMotion m_muscles;
    ShoulderMap m_shoulders;
    std::array<Cloth, GARMENTS> m_clothes{};
    std::optional<Hair> m_hair{};
    std::vector<Junk::Core::Vec3> m_rest{};
    std::vector<Junk::Core::Transform> m_moved{};
    bool m_settles = true;
    /// For how many more frames the hair falls into its place.
    int m_falling = 0;
    /// Where the head and the middle of the chest were when the hair was last moved on.
    Junk::Core::Transform m_swungHead{};
    Junk::Core::Vec3 m_swungChest{};
};

}  // namespace MakersDozen::Creator
