/// \file
/// Paints a tattoo into the skin. Its ink lies under the skin's colour, which it is seen through.

#include "SkinMark.slang"

[[vk::binding(12, 0)]]
Texture2D picture;

/// How dark ink gets, and what light the skin over it sends back.
static const float DENSEST = 0.985;
static const float3 HAZE = float3(0.016, 0.020, 0.028);
/// How much of the colour of its own bright ink shows whatever the skin is like.
static const float OWN_COLOUR = 0.16;
static const float3 OLD_BLACK = float3(0.045, 0.085, 0.100);
static const float FADES = 0.16;
/// Over how many metres ink runs when it is fresh, and how much further when it is old.
static const float SPREAD = 0.0006;
static const float SPREADS = 0.0022;

[shader("fragment")]
float4 fragmentMain(MarkVaryings input) : SV_Target0 {
    const float age = mark.look.x;
    const float4 printed = printedAt(mark.print, picture, linearSampler, input.place, SPREAD + SPREADS * age);
    const float3 fresh = printed.rgb / max(printed.a, 1.0e-3);
    const float3 ink = lerp(fresh, max(fresh, OLD_BLACK), age);
    const SkinPlace at = placeAt(canvasFromSkin(mark.skin, input.uv));
    const float3 skin = bareSkin(at);
    const float3 inked = lerp(skin * ink, ink * sqrt(skin), OWN_COLOUR) + HAZE * sqrt(skin);
    const float cover = printed.a * DENSEST * (1.0 - FADES * age * age);
    return float4(withHair(inked, at).rgb * cover, cover);
}
