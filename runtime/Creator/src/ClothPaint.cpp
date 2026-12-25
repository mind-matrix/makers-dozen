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
constexpr float NOWHERE = -1.0f;

}  // namespace

float patternRepeat(const GarmentDesign& design) noexcept {
    return FINEST_REPEAT * std::pow(LARGEST_REPEAT / FINEST_REPEAT, std::clamp(design.m_patternSize, 0.0f, 1.0f));
}

ClothPaint paintFor(
    const GarmentDesign& design,
    const GarmentPanels& panels,
    std::span<const float, GarmentDesign::PICTURES> shapes) {
    ClothPaint paint{
        .m_colour = Vec4::fromVec3(linearColour(design.m_colour), panels.m_side),
        .m_pattern = Vec4::fromVec3(linearColour(design.m_patternColour), static_cast<float>(design.m_pattern)),
        .m_trim = Vec4::fromVec3(linearColour(design.m_trimColour), patternRepeat(design)),
        .m_under = Vec4::fromVec3(linearColour(design.m_underColour), fabricLook(design.m_fabric).m_fading)};
    for (std::size_t index = 0; index < GarmentDesign::PICTURES; ++index) {
        const ClothPicture& picture = design.m_pictures[index];
        const float shape = shapes[index];
        const float turn = picture.m_turn * std::numbers::pi_v<float> / 180.0f;
        const bool isThere = picture.m_number != 0 && shape > 0.0f;
        paint.m_pictures[index] = {
            picture.m_across, picture.m_down, picture.m_size, isThere ? static_cast<float>(picture.m_place) : NOWHERE};
        paint.m_turns[index] = {
            std::cos(turn), std::sin(turn), std::min(shape, 1.0f), shape > 1.0f ? 1.0f / shape : 1.0f};
    }
    for (std::size_t panel = 0; panel < std::min(panels.m_panels.size(), MOST_PANELS); ++panel) {
        const GarmentPanels::Panel& piece = panels.m_panels[panel];
        paint.m_panels[panel] = {piece.m_origin.x, piece.m_origin.y, static_cast<float>(piece.m_place), 0.0f};
    }
    return paint;
}

}  // namespace MakersDozen::Creator
