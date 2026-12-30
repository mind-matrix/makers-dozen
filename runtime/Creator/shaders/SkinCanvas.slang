/// \file
/// Paints a character's skin into its texture.

#include "SkinTone.slang"

struct CanvasVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
CanvasVaryings vertexMain([[vk::location(0)]] float2 corner) {
    CanvasVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.uv = float2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
    return output;
}

/// The colour of the skin and, in alpha, how much of it is free of hair.
[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const SkinPlace at = placeAt(input.uv);
    if (!at.isSkin) {
        return float4(photographed(at.uv), 1.0);
    }
    return withHair(bareSkin(at), at);
}
