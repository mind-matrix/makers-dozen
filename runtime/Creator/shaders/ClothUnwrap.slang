/// \file
/// Lays a garment out in a texture as other programs know it, from the maps that `HumanCloth.slang` draws it with.

#include "ClothSurface.slang"

/// As `MakersDozen::Creator::ClothUnwrap`.
struct ClothUnwrap {
    ClothMaterial cloth;
    /// x: what is laid out: 0 for colours, 1 for normals, 2 for the finish.
    float4 choice;
};

[[vk::binding(0, 0)]]
ConstantBuffer<ClothUnwrap> paint;
[[vk::binding(1, 0)]]
Texture2D albedoTexture;
[[vk::binding(2, 0)]]
Texture2D normalTexture;
[[vk::binding(3, 0)]]
Texture2D weaveTexture;
[[vk::binding(4, 0)]]
SamplerState linearSampler;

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

[shader("fragment")]
float4 fragmentMain(CanvasVaryings input) : SV_Target0 {
    const float4 painted = albedoTexture.Sample(linearSampler, input.uv);
    const float4 threads = weaveTexture.Sample(linearSampler, input.uv * paint.cloth.weave.z);
    if (paint.choice.x < 0.5) {
        return float4(clothAlbedo(paint.cloth, painted, threads), 1.0);
    }
    const float4 detail = normalTexture.Sample(linearSampler, input.uv);
    if (paint.choice.x > 1.5) {
        return float4(1.0, clothFinish(paint.cloth, detail, painted.a), 1.0);
    }
    const float2 slope = clothSlope(paint.cloth, detail.xy, threads, painted.a);
    return float4(normalize(float3(slope.x, slope.y, 1.0)) * 0.5 + 0.5, 1.0);
}
