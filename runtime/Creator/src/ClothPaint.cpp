#include "MakersDozen/Creator/ClothPaint.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "MakersDozen/Creator/ColourImage.h"
#include "MakersDozen/Creator/FabricWeave.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec4;

/// The repeats of the finest and the largest pattern, in metres.
constexpr float FINEST_REPEAT = 0.006f;
constexpr float LARGEST_REPEAT = 0.200f;
/// How pale cloth of any fabric gets where it has worn off, at the most.
constexpr float MOST_FADED = 1.4f;

float fadingOf(const GarmentDesign& design) noexcept {
    const float own = fabricLook(design.m_fabric).m_fading;
    return own + (MOST_FADED - own) * std::clamp(design.m_wear, 0.0f, 1.0f);
}

std::array<Vec4, MOST_PANELS> paintFor(const GarmentPanels& panels) {
    std::array<Vec4, MOST_PANELS> pieces{};
    for (std::size_t panel = 0; panel < std::min(panels.m_panels.size(), MOST_PANELS); ++panel) {
        const GarmentPanels::Panel& piece = panels.m_panels[panel];
        pieces[panel] = {piece.m_origin.x, piece.m_origin.y, static_cast<float>(piece.m_place), 0.0f};
    }
    return pieces;
}

}  // namespace

float patternRepeat(const GarmentDesign& design) noexcept {
    return FINEST_REPEAT * std::pow(LARGEST_REPEAT / FINEST_REPEAT, std::clamp(design.m_patternSize, 0.0f, 1.0f));
}

ClothPaint paintFor(const GarmentDesign& design, const GarmentPanels& panels) {
    const float turn = design.m_patternTurn * std::numbers::pi_v<float> / 180.0f;
    return {
        .m_colour = Vec4::fromVec3(linearColour(design.m_colour), panels.m_side),
        .m_pattern = Vec4::fromVec3(linearColour(design.m_patternColour), static_cast<float>(design.m_pattern)),
        .m_trim = Vec4::fromVec3(linearColour(design.m_trimColour), patternRepeat(design)),
        .m_sleeves = Vec4::fromVec3(linearColour(design.m_sleeveColour), fadingOf(design)),
        .m_turn = {std::cos(turn), std::sin(turn), 0.0f, 0.0f},
        .m_panels = paintFor(panels)};
}

ClothPrintPaint
paintFor(const ClothPicture& picture, const GarmentDesign& design, const GarmentPanels& panels, float shape) {
    return {
        .m_print = paintFor(picture.m_print, static_cast<float>(picture.m_place), shape),
        .m_cloth = {panels.m_side, fadingOf(design), 0.0f, 0.0f},
        .m_panels = paintFor(panels)};
}

}  // namespace MakersDozen::Creator
