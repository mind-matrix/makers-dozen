#pragma once

#include <span>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/DirectionMap.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// How far points are from the skin of a head to within the thickness of a layer of hair: the distance that another
/// measure gives, less what it gives for the skin nearby.
class ScalpDistance final : public SkinDistanceInterface {
public:
    /// `skin` is measured around a head with `middle` inside of it. It must outlive this. `places` are on the skin.
    ScalpDistance(
        const SkinDistanceInterface& skin,
        std::span<const Junk::Core::Vec3> places,
        const Junk::Core::Vec3& middle);

    [[nodiscard]] SurfaceDistance at(const Junk::Core::Vec3& point) const override;

private:
    const SkinDistanceInterface& m_skin;
    Junk::Core::Vec3 m_middle;
    DirectionMap m_strays;
};

}  // namespace MakersDozen::Creator
