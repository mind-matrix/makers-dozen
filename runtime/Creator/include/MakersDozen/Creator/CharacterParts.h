#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Rhi/ResourceHandle.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/FittedCloth.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/MovingPart.h"
#include "MakersDozen/Creator/RefinedSurface.h"
#include "MakersDozen/Creator/SoftMotion.h"
#include "MakersDozen/Creator/Soles.h"
#include "MakersDozen/Creator/Strands.h"
#include "MakersDozen/Creator/SurfaceLooks.h"
#include "MakersDozen/Creator/SurfaceMapsInterface.h"
#include "MakersDozen/Creator/WornCloth.h"

namespace MakersDozen::Creator {

/// Everything a character that is shown consists of, for taking it elsewhere. What it points to stays as it is until
/// its model shows another recipe.
struct CharacterParts {
    /// A garment, the shoes, or the teeth.
    struct Cloth {
        std::string_view m_name{};
        /// Which garment of the motion it is.
        std::size_t m_place = 0;
        /// As `GarmentWear::m_layer`; 0 for the teeth.
        std::uint8_t m_layer = 0;
        const Garment* m_garment = nullptr;
        const FittedCloth* m_fitted = nullptr;
        ClothLook m_look{};
        /// Whether its textures tell how rough it is and what of it is metal.
        bool m_hasFinish = false;
        /// The textures of `ClothUnwrap.slang`, in their order.
        std::shared_ptr<SurfaceMapsInterface> m_maps{};
    };

    /// Hair that stays close to the skin.
    struct ShortHair {
        HairGroup m_group = HairGroup::BROW;
        Strands m_strands{};
        std::vector<HairRoot> m_roots{};
    };

    const BodyShape* m_body = nullptr;
    const SoftMotion* m_soft = nullptr;
    Soles m_soles{};
    std::span<const WornCloth> m_worn{};

    /// The skin, drawn in where clothes lie on it.
    FittedCloth m_skin{};
    /// The names of the muscles, the muscle under each point of the skin, how much the point follows it, and how far
    /// along it the point lies.
    std::span<const std::string> m_muscleNames{};
    std::vector<std::uint8_t> m_muscles{};
    std::vector<std::array<float, 2>> m_follows{};
    /// How much of its surroundings each render vertex of the skin sees, from 0 to 1, and 1 where it belongs to the
    /// head.
    std::vector<std::array<float, 2>> m_complexion{};
    SkinLook m_skinLook{};
    /// The textures of `SkinUnwrap.slang`, in their order, but for the last.
    std::shared_ptr<SurfaceMapsInterface> m_skinMaps{};

    EyeLook m_eyeLook{};
    std::array<std::size_t, 2> m_eyeJoints{};
    std::vector<Cloth> m_clothes{};
    std::span<const FittedAccessory> m_accessories{};

    WornHair m_hair{};
    /// Whether the hair of the head turns around itself.
    bool m_coils = false;
    std::vector<ShortHair> m_shortHair{};
    HairInks m_inks{};
    /// The middle of the head, and how large it is against the template's.
    Junk::Core::Vec3 m_headMiddle{};
    float m_headScale = 1.0f;
};

}  // namespace MakersDozen::Creator
