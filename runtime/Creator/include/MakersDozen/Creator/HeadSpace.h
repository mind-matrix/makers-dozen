#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// The space around a head, neck and shoulders, which takes what was made for the template's head to any other body's.
///
/// Places on the template are given from the middle of its eyes, at its scale. A grid around the template's head holds
/// how far the body's skin near each grid point lies from the template's, so everything between moves along smoothly:
/// hair combed on the template fits every head without being combed again, and the distance to the template's skin,
/// measured once, serves every body.
class HeadSpace final : public SkinDistanceInterface {
public:
    /// How many skin points each grid point follows.
    static constexpr std::size_t FOLLOWED = 12;

    /// Reads the arrays of `hair/head.mdca`, which `tools/CreatorBake` writes, for bodies of `surfaceSize` surface
    /// vertices. Returns `nullptr`, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<HeadSpace> create(const ArrayFile& file, std::size_t surfaceSize);

    /// Fits the space to `body`, whose head is `scale` times as large as the template's and whose clothes stand
    /// `clothing` metres off the skin below the neck.
    void fit(const BodyShape& body, float scale, float clothing);

    /// Where `place`, a place on the template, is on the body the space was last fitted to.
    [[nodiscard]] Junk::Core::Vec3 fitted(const Junk::Core::Vec3& place) const;

    /// The place on the template that `fitted` takes to `point`.
    [[nodiscard]] Junk::Core::Vec3 onTemplate(const Junk::Core::Vec3& point) const;

    /// The distance from `point`, on the fitted body, to its skin.
    [[nodiscard]] SurfaceDistance at(const Junk::Core::Vec3& point) const override;

    /// How large the head is against the template's.
    [[nodiscard]] float scale() const noexcept;

    /// The distance to the template's skin, from places on the template.
    [[nodiscard]] const DistanceField& templateSkin() const noexcept;

    /// How far clothes stand off the skin in the hair combed on the template.
    [[nodiscard]] float templateClothing() const noexcept;

private:
    HeadSpace() = default;

    /// How far the body's skin around `place` lies from the template's.
    [[nodiscard]] Junk::Core::Vec3 shift(const Junk::Core::Vec3& place) const;

    DistanceField m_skin;
    GridBox m_grid{};
    /// `FOLLOWED` vertices of the body's surface per grid point, and how strongly each pulls, in 255ths.
    std::vector<std::uint16_t> m_followed;
    std::vector<std::uint8_t> m_pulls;
    /// Where the followed vertices are on the template, blended by their pulls, per grid point.
    std::vector<Junk::Core::Vec3> m_rests;
    /// The direction away from the skin where clothes move the hair, and nothing elsewhere.
    std::vector<Junk::Core::Vec3> m_clothed;
    std::vector<Junk::Core::Vec3> m_shifts;
    float m_templateClothing = 0.0f;
    Junk::Core::Vec3 m_eyes{};
    float m_scale = 1.0f;
};

}  // namespace MakersDozen::Creator
