/// \file
/// Draws a texture at half its size: a mip level from the one above it.

[[vk::binding(0, 0)]]
Texture2D aboveTexture;
[[vk::binding(1, 0)]]
SamplerState linearSampler;

struct HalveVaryings {
    float4 position : SV_Position;
    [[vk::location(0)]] float2 uv;
};

[shader("vertex")]
HalveVaryings vertexMain([[vk::location(0)]] float2 corner) {
    HalveVaryings output;
    output.position = float4(corner, 0.0, 1.0);
    output.uv = float2(corner.x * 0.5 + 0.5, 0.5 - corner.y * 0.5);
    return output;
}

[shader("fragment")]
float4 fragmentMain(HalveVaryings input) : SV_Target0 {
    return aboveTexture.SampleLevel(linearSampler, input.uv, 0.0);
}
