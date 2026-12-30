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
};

/// Adds the upper legs and the yokes of a fork to the handlebars, and the lower legs to the front hub.
void addFork(CycleDraft& cycle, const ForkPlan& plan);

/// Adds a brake caliper on a disc `radius` large at `across` to `hub`, `angle` radians ahead of straight up.
void addCaliper(
    MeshDraft& hub,
    const Junk::Core::Vec3& axle,
    float across,
    float radius,
    float angle,
    const CycleDraft& cycle);

/// Adds the arm of the rear wheel to the rear hub, with its chain and the caliper of its brake, whose disc is `disc`
/// large.
void addSwingarm(CycleDraft& cycle, float disc, Dress dress);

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
};

void addMotor(CycleDraft& cycle, const EnginePlan& plan);

/// Adds the foot rests with the pedals beside them.
void addPegs(CycleDraft& cycle, float inner);

/// Adds the silencers that `plan` has to `draft`, each with its header pipe through `header`, at the right.
void addExhausts(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const CyclePlan& plan,
    float flatness,
    std::initializer_list<Junk::Core::Vec3> header);

/// Adds the mirrors that `plan` has.
void addMirrors(CycleDraft& cycle, const CyclePlan& plan, Dress housing);

/// How the head lamps, or the tail lamps, of `recipe` are drawn.
[[nodiscard]] Dress headLampOf(const CycleDraft& cycle);
[[nodiscard]] Dress tailLampOf(const CycleDraft& cycle);

}  // namespace MakersDozen::Vehicles
