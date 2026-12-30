#pragma once

#include <array>
#include <initializer_list>

#include "CycleParts.h"
#include "CyclePlan.h"

namespace MakersDozen::Vehicles {

/// The measures of a telescopic fork, in metres. Places along it are from the upper end of its axis.
struct ForkPlan {
    /// How far its legs are from the middle, and how far ahead of the axis that it turns around.
    float m_across = 0.10f;
    float m_ahead = 0.03f;
    float m_upperRadius = 0.027f;
    float m_lowerRadius = 0.021f;
    /// Where the upper tubes start and end.
    float m_top = 0.018f;
    float m_upperEnd = -0.30f;
    /// Where the two yokes are that hold the legs.
    std::array<float, 2> m_yokes{0.0f, -0.17f};
    Dress m_upper{Finish::TRIM};
    Dress m_lower{Finish::STEEL, static_cast<std::uint32_t>(Metal::ALUMINIUM)};
    /// What holds the axle.
    Dress m_foot{Finish::STEEL, static_cast<std::uint32_t>(Metal::BLACK)};
    Dress m_yoke{Finish::STEEL, static_cast<std::uint32_t>(Metal::ALUMINIUM)};
};

/// Adds the upper legs and the yokes of a fork to the handlebars, the lower legs to the front hub, and the head that it
/// turns in to the body.
void addFork(CycleDraft& cycle, const ForkPlan& plan);

/// Where a brake caliper is: on a disc `m_radius` large at `m_across`, `m_angle` radians ahead of straight up. It is
/// bolted to `m_mount`.
struct CaliperPlan {
    float m_across = 0.0f;
    float m_radius = 0.16f;
    float m_angle = 0.0f;
    Junk::Core::Vec3 m_mount{};
};

/// Adds a brake caliper to what follows the wheel around `axle`.
void addCaliper(MeshDraft& hub, const Junk::Core::Vec3& axle, const CaliperPlan& plan, const CycleDraft& cycle);

/// The arm of a rear wheel with a chain.
struct ArmPlan {
    /// How large the disc of its brake is, and where that is.
    float m_disc = 0.11f;
    float m_discPlace = -0.095f;
    /// Whether it has a brace above, or is one beam at each side.
    bool m_isBraced = false;
    Dress m_dress{Finish::STEEL, static_cast<std::uint32_t>(Metal::ALUMINIUM)};
};

/// Adds the arm of the rear wheel to the rear hub, with its chain and the caliper of its brake.
void addSwingarm(CycleDraft& cycle, const ArmPlan& plan);

/// What an engine between the wheels of a motorcycle looks like, on the usual cycle.
struct EnginePlan {
    /// The middle of the crankcase and half its size.
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_half{0.12f, 0.12f, 0.18f};
    /// The upper end of the cylinders, and half their size across.
    Junk::Core::Vec3 m_head{};
    float m_halfWide = 0.10f;
    float m_halfDeep = 0.085f;
    std::size_t m_fins = 0;
    Dress m_cover{Finish::ENGINE};
};

void addMotor(CycleDraft& cycle, const EnginePlan& plan);

/// Adds the foot rests with the pedals beside them, on brackets that are bolted to the frame at `inner`. On a racing
/// bike they are behind plates for the heels.
void addPegs(CycleDraft& cycle, float inner);

/// Adds the silencers that `plan` has to `draft`, each with its header pipe through `header`, at the right.
void addExhausts(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const CyclePlan& plan,
    float flatness,
    std::initializer_list<Junk::Core::Vec3> header);

/// Adds the mirrors that `plan` has.
void addMirrors(CycleDraft& cycle, const CyclePlan& plan, MirrorKind kind, Dress housing, Dress stalk);

/// How the head lamps, or the tail lamps, of `recipe` are drawn.
[[nodiscard]] Dress headLampOf(const CycleDraft& cycle);
[[nodiscard]] Dress tailLampOf(const CycleDraft& cycle);

}  // namespace MakersDozen::Vehicles
