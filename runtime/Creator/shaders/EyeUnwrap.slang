/// \file
/// Lays an eye out in a texture as other programs know it, seen from straight ahead: the ball fills the texture from
/// edge to edge.

#include "EyeSurface.slang"

/// As `MakersDozen::Creator::EyeUnwrap`.
struct EyeUnwrap {
    EyeMaterial eye;
    /// x: what is laid out: 0 for colours, 1 for the light a place sees and its roughness.
    float4 choice;
};

[[vk::binding(0, 0)]]
ConstantBuffer<EyeUnwrap> paint;

static const float WET_ROUGHNESS = 0.11;
/// How much brighter than its middle the light that gathers in an iris makes it.
static const float GATHERED = 1.35;

struct CanvasVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 place;
};

[shader("vertex")]
CanvasVaryings vertexMain([[vk::location(0)]] float2 corner) {
    CanvasVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.place = corner;
    return output;
}

[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const float2 place = input.place;
    const float ahead = max(sqrt(saturate(1.0 - dot(place, place))), 0.05);
    const float2 facing = float2(atan2(place.y, ahead), atan2(place.x, ahead));
    if (paint.choice.x < 0.5) {
        const float3 iris = irisColour(paint.eye, place / IRIS_RADIUS) * GATHERED;
        return float4(eyeAlbedo(paint.eye, place, -abs(facing.y), iris), 1.0);
    }
    return float4(eyeShade(paint.eye, facing).occlusion, WET_ROUGHNESS, 0.0, 1.0);
}
