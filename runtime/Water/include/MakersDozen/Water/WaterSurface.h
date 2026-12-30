#pragma once

#include <memory>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Water/HullMirror.h"
#include "MakersDozen/Water/HullOpening.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Water {

/// How water looks where the light comes out of it again, as shares of the light that enters it.
struct WaterLook {
    Junk::Core::Vec3 m_deep{0.012f, 0.050f, 0.058f};
    /// Where the light shines through the crests of waves.
    Junk::Core::Vec3 m_crests{0.050f, 0.170f, 0.150f};
    /// The largest slope of the ripples that are too small for the waves.
    float m_ripples = 0.16f;
    /// The distance at which haze hides half of a lake that something else draws on beyond the reach of this one, in
    /// metres. 0 for one that ends in the haze close by.
    float m_haze = 0.0f;
};

/// Draws a lake up to the horizon: its waves and ripples mirror the environment of the renderer, the lamps and the
/// boats on it, boxes of `Junk::Render::Occluder` show in it darkly, wakes and their foam lie on it, and spray flies
/// above it.
class WaterSurface final {
public:
    /// How many hulls keep water out at once. The others are drawn with the water inside them.
    static constexpr std::size_t MOST_OPENINGS = 4;
    /// How many boats it mirrors at once.
    static constexpr std::size_t MOST_MIRRORS = 4;

    /// Prepares the water, out of sight at first. `renderer` and `scene` must outlive it. Returns `nullptr`, after
    /// logging the reason, when the device fails or the scene is full.
    [[nodiscard]] static std::unique_ptr<WaterSurface>
    create(Junk::Render::ForwardRenderer& renderer, Junk::Render::SceneGraph& scene, Junk::Render::QualityTier tier);

    ~WaterSurface();
    WaterSurface(const WaterSurface&) = delete;
    WaterSurface& operator=(const WaterSurface&) = delete;

    void setLook(const WaterLook& look);
    /// Whether the water is drawn.
    void show(bool isShown);

    /// Draws `lake` as it is now, most finely around `middle` and the farther the higher that is, none of it in
    /// `openings`, and `mirrors` in it. Returns `false`, after logging the reason, when the device fails.
    bool update(
        const Lake& lake,
        const Junk::Core::Vec3& middle,
        std::span<const HullOpening> openings,
        std::span<const HullMirror> mirrors);

private:
    struct State;

    explicit WaterSurface(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Water
