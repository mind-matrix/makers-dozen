/// \file
/// Smooths hair in the finished picture, and nothing else. Hair takes how much of a pixel it covers from the picture's
/// alpha, which is 1 everywhere else. Where there is hair, the pixel is blended with its neighbours along the
/// strands, whose direction is read from the picture, so strands thinner than a pixel join up to fine lines while the
/// contrast between them stays. Where hair ends on skin or cloth, the edge is softened across as well. Where hair is so
/// sparse that only some samples of a pixel hold any, the pixels around are averaged, which shows as thin hair instead
/// of dots.
///
/// Pixels without hair cost five texture reads, those with hair 19.

#include "Junk/Render/PostProcess.slang"

struct HairSmoothingParameters {
    /// How far along the strands pixels are blended, in pixels.
    float reach;
    /// How far the edges of hair are softened, in pixels.
    float softness;
};

[[vk::binding(0, 1)]]
ConstantBuffer<HairSmoothingParameters> smoothing;

/// How far apart the pixels are that the direction of the strands is read from.
static const float APART = 1.5;
static const int STEPS = 3;

/// The picture `away` pixels from `uv` and, in alpha, how much of it is hair.
float4 sampled(float2 uv, float2 away) {
    const float4 seen = junkSampleSourceOffset(uv, away);
    return float4(seen.rgb, 1.0 - seen.a);
}

float brightness(float4 colour) {
    return dot(colour.rgb, float3(0.299, 0.587, 0.114));
}

[shader("fragment")]
float4 hairSmoothingFragment(JunkPostProcessVaryings input) : SV_Target0 {
    const float2 uv = input.uv;
    const float4 here = sampled(uv, float2(0.0, 0.0));
    const float4 up = sampled(uv, float2(0.0, -APART));
    const float4 down = sampled(uv, float2(0.0, APART));
    const float4 left = sampled(uv, float2(-APART, 0.0));
    const float4 right = sampled(uv, float2(APART, 0.0));
    const float most = max(here.a, max(max(up.a, down.a), max(left.a, right.a)));
    if (most < 0.01) {
        return float4(here.rgb, 1.0);
    }
    const float4 upLeft = sampled(uv, float2(-APART, -APART));
    const float4 upRight = sampled(uv, float2(APART, -APART));
    const float4 downLeft = sampled(uv, float2(-APART, APART));
    const float4 downRight = sampled(uv, float2(APART, APART));

    const float centre = brightness(here);
    const float4 middles = float4(brightness(up), brightness(right), brightness(down), brightness(left));
    const float4 corners =
        float4(brightness(upLeft), brightness(upRight), brightness(downRight), brightness(downLeft));
    const float4 across = float4(
        middles.x - corners.x + centre - middles.w,
        corners.y - middles.x + middles.y - centre,
        middles.y - centre + corners.z - middles.z,
        centre - middles.w + middles.z - corners.w);
    const float4 downwards = float4(
        middles.w - corners.x + centre - middles.x,
        centre - middles.x + middles.y - corners.y,
        middles.z - centre + corners.z - middles.y,
        corners.w - middles.w + middles.z - centre);
    const float steepAcross = dot(across, across);
    const float steepDown = dot(downwards, downwards);
    const float both = dot(across, downwards);
    const float spread = steepAcross - steepDown;
    const float size = sqrt(spread * spread + 4.0 * both * both);
    float2 along = float2(-2.0 * both, spread + size);
    along = dot(along, along) > 1.0e-10 ? normalize(along) : (spread > 0.0 ? float2(0.0, 1.0) : float2(1.0, 0.0));
    const float agree = saturate(size / (steepAcross + steepDown + 1.0e-4) * 1.5);

    const float covered = (here.a * 2.0 + up.a + down.a + left.a + right.a +
                           (upLeft.a + upRight.a + downLeft.a + downRight.a) * 0.5) / 8.0;
    const float edge = saturate(4.0 * covered * (1.0 - covered));
    const float2 slope = float2(
        right.a - left.a + 0.5 * (upRight.a + downRight.a - upLeft.a - downLeft.a),
        down.a - up.a + 0.5 * (downLeft.a + downRight.a - upLeft.a - upRight.a));
    const float sparse = edge * (1.0 - smoothstep(0.3, 1.2, length(slope)));
    float3 sum = here.rgb;
    float weights = 1.0;
    for (int index = 1; index <= STEPS; ++index) {
        const float share = float(index) / float(STEPS);
        const float weight = exp(-1.6 * share * share) * agree;
        for (int way = -1; way <= 1; way += 2) {
            const float4 near = sampled(uv, along * (share * smoothing.reach * float(way)));
            const float alike = weight * lerp(1.0, saturate(near.a * 1.5 + 0.1), saturate(here.a * 2.0));
            sum += near.rgb * alike;
            weights += alike;
        }
    }
    const float2 side = float2(-along.y, along.x) * smoothing.softness;
    for (int ring = 1; ring <= 2; ++ring) {
        const float weight = edge * (ring == 1 ? 0.8 : 0.35);
        sum += (sampled(uv, side * float(ring)).rgb + sampled(uv, -side * float(ring)).rgb) *
               weight;
        weights += 2.0 * weight;
    }
    const float3 around = (here.rgb * 2.0 + (up.rgb + down.rgb + left.rgb + right.rgb) * 1.5 + upLeft.rgb + upRight.rgb +
                           downLeft.rgb + downRight.rgb) / 12.0;
    const float3 smoothed = lerp(sum / weights, around, sparse);
    return float4(lerp(here.rgb, smoothed, saturate(most * 2.0)), 1.0);
}
