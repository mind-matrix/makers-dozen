#include "MakersDozen/Creator/HairStyling.h"

#include <array>
#include <cstddef>

namespace MakersDozen::Creator {

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(HairStyle::COUNT)>
    FILES{"", "buzz", "crop", "side_part", "swept_back", "bob", "long", "wavy", "curly", "afro", "ponytail"};

}  // namespace

HairStyling stylingOf(HairStyle style) {
    switch (style) {
        case HairStyle::BUZZ:
            return {
                .m_combing = Combing::FORWARD,
                .m_points = 3,
                .m_width = 0.00015f,
                .m_top = {0.004f, 0.012f},
                .m_sides = {0.003f, 0.007f},
                .m_combStrength = 30.0f,
                .m_weight = 0.0f,
                .m_volume = 0.0f,
                .m_locks = 0,
                .m_stray = 0.0006f,
                .m_roughness = 0.45f};
        case HairStyle::CROP:
            return {
                .m_combing = Combing::FORWARD,
                .m_points = 7,
                .m_width = 0.00020f,
                .m_top = {0.028f, 0.060f},
                .m_sides = {0.008f, 0.020f},
                .m_shorterBehind = 0.35f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.05f,
                .m_weight = 10.0f,
                .m_volume = 0.013f,
                .m_locks = 520,
                .m_gather = 0.62f,
                .m_curlRadius = 0.0015f,
                .m_curlPitch = 0.045f,
                .m_stray = 0.0035f,
                .m_stiffness = 0.9f,
                .m_roughness = 0.42f};
        case HairStyle::SIDE_PART:
            return {
                .m_combing = Combing::PARTED,
                .m_points = 10,
                .m_width = 0.00020f,
                .m_top = {0.065f, 0.110f},
                .m_sides = {0.012f, 0.030f},
                .m_shorterBehind = 0.45f,
                .m_parting = 0.42f,
                .m_narrowSide = 0.30f,
                .m_combStrength = 46.0f,
                .m_combReach = 0.10f,
                .m_weight = 13.0f,
                .m_lift = 0.42f,
                .m_volume = 0.018f,
                .m_tucked = 0.80f,
                .m_locks = 460,
                .m_gather = 0.55f,
                .m_curlRadius = 0.0016f,
                .m_curlPitch = 0.08f,
                .m_stray = 0.0030f,
                .m_stiffness = 0.85f,
                .m_roughness = 0.36f};
        case HairStyle::SWEPT_BACK:
            return {
                .m_combing = Combing::BACK,
                .m_points = 11,
                .m_width = 0.00020f,
                .m_top = {0.085f, 0.150f},
                .m_sides = {0.018f, 0.045f},
                .m_combStrength = 48.0f,
                .m_combReach = 0.16f,
                .m_weight = 12.0f,
                .m_lift = 0.40f,
                .m_volume = 0.020f,
                .m_locks = 420,
                .m_gather = 0.60f,
                .m_curlRadius = 0.0018f,
                .m_curlPitch = 0.10f,
                .m_stray = 0.0030f,
                .m_stiffness = 0.85f,
                .m_roughness = 0.33f};
        case HairStyle::BOB:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.80f,
                .m_points = 15,
                .m_width = 0.00024f,
                .m_top = {0.36f, 0.36f},
                .m_sides = {0.30f, 0.30f},
                .m_cut = {-0.078f, -0.135f},
                .m_parting = 0.22f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.10f,
                .m_weight = 26.0f,
                .m_volume = 0.021f,
                .m_locks = 360,
                .m_gather = 0.58f,
                .m_curlRadius = 0.0022f,
                .m_curlPitch = 0.16f,
                .m_stray = 0.0035f,
                .m_stiffness = 0.34f,
                .m_roughness = 0.30f};
        case HairStyle::LONG:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.72f,
                .m_points = 21,
                .m_width = 0.00026f,
                .m_top = {0.70f, 0.70f},
                .m_sides = {0.62f, 0.62f},
                .m_cut = {-0.24f, -0.46f},
                .m_parting = 0.04f,
                .m_combStrength = 34.0f,
                .m_combReach = 0.10f,
                .m_weight = 40.0f,
                .m_volume = 0.019f,
                .m_locks = 420,
                .m_gather = 0.52f,
                .m_curlRadius = 0.0045f,
                .m_curlPitch = 0.24f,
                .m_stray = 0.0050f,
                .m_uneven = 0.20f,
                .m_stiffness = 0.16f,
                .m_roughness = 0.29f};
        case HairStyle::WAVY:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.78f,
                .m_points = 26,
                .m_width = 0.00026f,
                .m_top = {0.62f, 0.62f},
                .m_sides = {0.54f, 0.54f},
                .m_cut = {-0.17f, -0.38f},
                .m_parting = 0.30f,
                .m_combStrength = 32.0f,
                .m_combReach = 0.10f,
                .m_weight = 34.0f,
                .m_volume = 0.024f,
                .m_locks = 230,
                .m_gather = 0.60f,
                .m_curlRadius = 0.0105f,
                .m_curlPitch = 0.095f,
                .m_stray = 0.0022f,
                .m_uneven = 0.16f,
                .m_stiffness = 0.24f,
                .m_roughness = 0.36f};
        case HairStyle::CURLY:
            return {
                .m_combing = Combing::PARTED,
                .m_share = 0.52f,
                .m_points = 36,
                .m_width = 0.00028f,
                .m_top = {0.11f, 0.24f},
                .m_sides = {0.09f, 0.22f},
                .m_parting = 0.15f,
                .m_combStrength = 16.0f,
                .m_combReach = 0.07f,
                .m_weight = 15.0f,
                .m_hold = 12.0f,
                .m_volume = 0.034f,
                .m_locks = 420,
                .m_gather = 0.80f,
                .m_curlRadius = 0.0085f,
                .m_curlPitch = 0.044f,
                .m_coils = true,
                .m_stray = 0.0050f,
                .m_stiffness = 0.55f,
                .m_roughness = 0.40f};
        case HairStyle::AFRO:
            return {
                .m_combing = Combing::OUTWARD,
                .m_share = 0.95f,
                .m_points = 16,
                .m_width = 0.00024f,
                .m_top = {0.030f, 0.105f},
                .m_sides = {0.024f, 0.090f},
                .m_combStrength = 30.0f,
                .m_combReach = 0.3f,
                .m_weight = 0.6f,
                .m_hold = 0.0f,
                .m_volume = 0.0f,
                .m_locks = 900,
                .m_gather = 0.45f,
                .m_curlRadius = 0.0030f,
                .m_curlPitch = 0.0105f,
                .m_coils = true,
                .m_stray = 0.0050f,
                .m_stiffness = 0.95f,
                .m_roughness = 0.58f};
        case HairStyle::PONYTAIL:
            return {
                .m_combing = Combing::TIED,
                .m_share = 0.72f,
                .m_points = 22,
                .m_width = 0.00025f,
                .m_top = {0.42f, 0.70f},
                .m_sides = {0.42f, 0.70f},
                .m_combStrength = 60.0f,
                .m_combReach = 10.0f,
                .m_weight = 0.0f,
                .m_hold = 0.0f,
                .m_volume = 0.0045f,
                .m_locks = 260,
                .m_gather = 0.55f,
                .m_curlRadius = 0.0040f,
                .m_curlPitch = 0.20f,
                .m_stray = 0.0035f,
                .m_uneven = 0.18f,
                .m_stiffness = 0.20f,
                .m_roughness = 0.30f};
        case HairStyle::BALD:
        case HairStyle::COUNT:
            break;
    }
    return {.m_share = 0.0f};
}

std::string_view hairFile(HairStyle style) noexcept {
    return style < HairStyle::COUNT ? FILES[static_cast<std::size_t>(style)] : std::string_view{};
}

}  // namespace MakersDozen::Creator
