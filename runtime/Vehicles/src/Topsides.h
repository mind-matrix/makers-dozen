#pragma once

#include "BoatParts.h"

namespace MakersDozen::Vehicles {

/// Where a chair for one is: the middle of its cushion, on top, and the height of the floor that its leg stands on.
struct ChairPlan {
    Junk::Core::Vec3 m_middle{};
    float m_floor = 0.0f;
    float m_halfWide = 0.24f;
    float m_backHeight = 0.42f;
};

/// Adds a chair on one leg that faces ahead.
void addChair(BoatDraft& boat, const ChairPlan& plan);

/// Where a sunshade or an arch stands: its feet at the left side, on the hull, and how high it is there.
struct CanopyPlan {
    Junk::Core::Vec3 m_foot{};
    float m_height = 1.9f;
    float m_front = 0.4f;
    float m_rear = -1.4f;
};

/// Adds what `VehicleRecipe::m_canopy` asks for.
void addCanopy(BoatDraft& boat, const CanopyPlan& plan);

/// Where a windscreen of bent panes in a frame stands: from its middle to its left end, along its foot and its top.
struct ScreenPlan {
    std::vector<Junk::Core::Vec3> m_foot{};
    std::vector<Junk::Core::Vec3> m_top{};
    /// Which of its points have a post.
    std::vector<std::size_t> m_posts{};
};

void addWindscreen(BoatDraft& boat, const ScreenPlan& plan, Dress frame);

}  // namespace MakersDozen::Vehicles
